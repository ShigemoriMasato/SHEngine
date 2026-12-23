#include "SpaceGame.h"
#include <Common/KeyConfig/KeyManager.h>
#include <Tool/ImGui/ImGuiWindowManager.h>
#include <Utility/MatrixFactory.h>
#include <Utility/MyMath.h>
#include <Space/SpaceGame/Common/MoveLimitGroups.h>
#include <Space/SpaceGame/Common/AreaTriggerNames.h>
#include <Space/SpaceGame/Gimmick/StartPoint/StartPoint.h>
#include <Space/SpaceGame/Gimmick/WhaleShow/WhaleShow.h>
#include <Space/SpaceGame/Save/SpaceSaveData.h>
#include <Tool/Binary/BinaryManager.h>
#include <algorithm>
#include <cmath>
#include <imgui/imgui.h>

SpaceGame::SpaceGame(const InitElement& element)
	: engine_(element.engine)
	, directContext_(element.engine->GetDirectCommandContext())
	, computeContext_(element.engine->GetComputeCommandContext())
	, engineInput_(element.engine->GetInput())
	, keyManager_(element.keyManager)
	, imguiManager_(element.imguiManager)
	, bezierEditor_(element.bezierEditor)
	, pathProfileEditor_(element.pathProfileEditor)
	, cameraController_(engine_->GetInput())
	, gameContainer_(element.bufferContainer->CreateChild("SpaceGame"))
	, cubeParticle_(kCubeParticleCount, true, gameContainer_)
	// 同じ親を渡すと中のコンテナ(Pool)が共有されてしまうため、専用の子コンテナを渡す
	, planeParticle_(kPlaneParticleCount, false, gameContainer_->CreateChild("PlaneParticle"))
	, fieldParticle_(StartScenery::kParticleCount, false, gameContainer_->CreateChild("FieldParticle"))
	, interactAreaRenderer_(&cubeParticle_)
	, bgm_("BGM/Main.mp3", SHEngine::SoundCategory::BGM) {
	cubeParticle_.Initialize(computeContext_);
	planeParticle_.Initialize(computeContext_);
	fieldParticle_.Initialize(computeContext_);
	planeParticle_.SetMeshShader("Mesh/Particle/Plane.MS.hlsl");
	const ModelData* octa = engine_->GetModelManager()->GetModelData(SHEngine::TestModel::Octahedron);
	moveLimit_.Initialize(octa, &player_.GetPosition());
	areaTrigger_.Initialize(octa, &player_.GetPosition());
	gimmicks_.push_back(std::make_unique<StartPoint>(&cubeParticle_, &planeParticle_, &fieldParticle_,
		computeContext_, bezierEditor_, engine_->GetTextureManager(),
		pathProfileEditor_, gameContainer_,
		&moveLimit_, &areaTrigger_));
	gimmicks_.push_back(std::make_unique<WhaleShow>(gameContainer_->CreateChild("WhaleShow"), &areaTrigger_));
	cubeParticle_.SetBlendMode(SHEngine::PSO::BlendStateID::Normal);
	planeParticle_.SetBlendMode(SHEngine::PSO::BlendStateID::Normal);
	fieldParticle_.SetBlendMode(SHEngine::PSO::BlendStateID::Normal);

	// cube は壁とインタラクトエリアの両方が使うので、どの区間にも入れない
	cubeParticle_.SetDrawProfilePath("共有/[描画] cube");
	planeParticle_.SetDrawProfilePath("StartPoint/[描画] plane");
	fieldParticle_.SetDrawProfilePath("StartPoint/[描画] field");
}

SpaceGame::~SpaceGame() {
	SaveConfigs();
	if (isInitialized_ && autoSave_ && !skipSaveOnExit_) {
		SaveProgress();
	}
}

void SpaceGame::Initialize(const Vector2& screenSize) {
	player_.Initialize();
	cameraController_.Initialize(screenSize, player_.GetPosition());

	// モデルの設定(テスト用の球を白で描く)
	SHEngine::ModelManager* modelManager = engine_->GetModelManager();
	const ModelData* sphere = modelManager->GetModelData(SHEngine::TestModel::Sphere);
	const ModelData* octa = modelManager->GetModelData(SHEngine::TestModel::Octahedron);

	playerRenderer_ = std::make_unique<InstancedModelRenderer>(sphere, 1);
	playerRenderer_->Initialize();
	playerInstances_.resize(1);
	guideGrid_.Initialize(octa, gameContainer_);

	// 移動制限
	RegisterMoveLimitGroups();

	// エリアトリガー
	RegisterAreaTriggers();

	cubeParticle_.SetCamera(cameraController_.GetCamera());
	planeParticle_.SetCamera(cameraController_.GetCamera());
	fieldParticle_.SetCamera(cameraController_.GetCamera());

	// ギミック(インタラクトエリアもここで登録される)
	const GimmickInitContext gimmickContext = { engine_->GetTextureManager(), engine_->GetModelManager(), &interactArea_ };
	for (const auto& gimmick : gimmicks_) {
		gimmick->SetCamera(cameraController_.GetCamera());
		gimmick->Initialize(gimmickContext);
	}

	// 続きから始める。再初期化のときは、最初からやり直す
	if (!isInitialized_) {
#ifdef USE_IMGUI
		autoSave_ = SpaceSaveOption::LoadAutoSave();
#endif
		if (autoSave_) {
			LoadProgress();
		}
		isInitialized_ = true;
	}

	// 全てのエリアが登録され、状態も復元された後に、柱を用意する
	interactAreaRenderer_.Initialize(interactArea_, computeContext_);

	// 再初期化で呼ばれたときは、鳴らし直さずに続ける
	if (!bgm_.IsPlaying()) {
		bgm_.Play({ .loop = true, .volume = 0.5f });
	}

	// ImGuiManagerに描画関数を登録する。再初期化で呼ばれても同じ項目になるよう、グループはここで指定する
	imguiManager_->PushGroup("Space");
	imguiManager_->Add([&]() {
		cameraController_.DrawImGui();
		}, "Camera");
	imguiManager_->Add([&]() {
		player_.DrawImGui();
		}, "Player");
	imguiManager_->Add([&]() {
		guideGrid_.DrawImGui();
		}, "Guide");
	imguiManager_->Add([&]() {
		moveLimit_.DrawEditorImGui();
		}, "MoveLimit");
	imguiManager_->Add([&]() {
		areaTrigger_.DrawEditorImGui();
		}, "AreaTrigger");
	imguiManager_->Add([&]() {
		interactArea_.DrawEditorImGui();
		}, "InteractArea");
	for (const auto& gimmick : gimmicks_) {
		imguiManager_->Add([target = gimmick.get()]() {
			target->DrawImGui();
			}, gimmick->GetName());
	}
	imguiManager_->Add([&]() {
		DrawSaveDataImGui();
		}, "SaveData");
	imguiManager_->PopGroup();
}

void SpaceGame::RegisterMoveLimitGroups() {
	moveLimit_.RegisterGroup(MoveLimitGroup::kStage, true);
}

void SpaceGame::RegisterAreaTriggers() {
	areaTrigger_.RegisterTrigger(AreaTriggerName::kTitle);
	areaTrigger_.RegisterTrigger(AreaTriggerName::kTutorial);
	areaTrigger_.RegisterTrigger(AreaTriggerName::kStartTrain);
	areaTrigger_.RegisterTrigger(AreaTriggerName::kWhale);
}

void SpaceGame::Update(float deltaTime) {
	inputState_ = MakeInput();

	if (keyManager_->GetKeyStates()[Key::Debug2]) {
		cameraController_.SwapDebugCamera();
	}

	// 移動方向は「現在のカメラの向き」基準にする(前フレームのカメラで決め、その後カメラを更新する)
	player_.Update(deltaTime, ToWorldMove(inputState_.move), inputState_.vertical);
	// 移動の直後に移動制限で位置を補正する
	player_.SetPosition(moveLimit_.Resolve(player_.GetPosition(), player_.GetRadius()));
	// 位置が確定したので、どのエリアにいるかを判定する
	areaTrigger_.Update();
	interactArea_.Update(player_.GetPosition(), inputState_.interact);

	// ギミック。インタラクトの処理もこの中で行う
	bool interacted = false;
	const GimmickUpdateContext gimmickContext = { deltaTime, player_.GetPosition(), cameraController_, inputState_.device };
	for (const auto& gimmick : gimmicks_) {
		interacted |= gimmick->Update(gimmickContext);
	}

	cameraController_.Update(deltaTime, player_.GetPosition(), inputState_);

	// 状態が変わったので、途中で落ちても続きから始められるように保存する
	if (interacted && autoSave_) {
		SaveProgress();
		skipSaveOnExit_ = false;
	}

	// インタラクトエリアの見た目(このフレームの SetState も反映する)
	interactAreaRenderer_.Update(deltaTime, interactArea_, player_.GetPosition());

	// パーティクル(Requestされたグラフ -> UpdateGraph の順に Compute へ積む)
	cubeParticle_.Update(computeContext_);
	planeParticle_.Update(computeContext_);
	fieldParticle_.Update(computeContext_);
	cubeParticle_.SetCamera(cameraController_.GetCamera());
	planeParticle_.SetCamera(cameraController_.GetCamera());
	fieldParticle_.SetCamera(cameraController_.GetCamera());
	for (const auto& gimmick : gimmicks_) {
		gimmick->UpdateParticle(deltaTime, computeContext_);
		gimmick->SetCamera(cameraController_.GetCamera());
	}

	UpdateRenderers();
}

void SpaceGame::DrawParticle() {
	cubeParticle_.Draw(directContext_);
	planeParticle_.Draw(directContext_);
	fieldParticle_.Draw(directContext_);
	for (const auto& gimmick : gimmicks_) {
		gimmick->DrawParticle(directContext_);
	}
}

void SpaceGame::Draw() {
	const Camera* camera = cameraController_.GetCamera();

	guideGrid_.Draw(directContext_, camera);
	moveLimit_.Draw(directContext_, camera);
	areaTrigger_.Draw(directContext_, camera);
	playerRenderer_->Draw(directContext_, camera);
	// 透けるもの(潜るときのクジラ)があるので、最後に描く
	for (const auto& gimmick : gimmicks_) {
		gimmick->Draw(directContext_, camera);
	}
}

void SpaceGame::DrawViewportImGui() {
	moveLimit_.DrawGizmo(cameraController_.GetCamera());
	areaTrigger_.DrawGizmo(cameraController_.GetCamera());
	interactArea_.DrawGizmo(cameraController_.GetCamera());
}

void SpaceGame::DrawImGui() {
#ifdef USE_IMGUI
	ImGui::Begin("SpaceStatus");
	ImGui::Text("Device  : %s", GetActiveDevice() == InputDevice::Controller ? "Controller" : "Keyboard/Mouse");
	ImGui::Text("Move    : %.2f, %.2f", inputState_.move.x, inputState_.move.y);
	ImGui::Text("Vertical: %.2f", inputState_.vertical);
	const Vector3& position = player_.GetPosition();
	ImGui::Text("Position: %.2f, %.2f, %.2f", position.x, position.y, position.z);
	ImGui::End();
#endif
}

InputDevice SpaceGame::GetActiveDevice() const {
	return keyManager_->GetActiveDevice();
}

void SpaceGame::SaveConfigs() const {
	// 調整値だけを保存する(実行中状態は保存しない)。初回はファイルが既定値で作られる
	player_.SaveConfig();
	cameraController_.SaveConfig();
	moveLimit_.Save();
	areaTrigger_.Save();
	interactArea_.Save();
	for (const auto& gimmick : gimmicks_) {
		gimmick->SaveConfig();
	}
}

bool SpaceGame::SaveProgress() const {
	SpaceSaveData data;
	data.playerPosition = player_.GetPosition();
	data.cameraYaw = cameraController_.GetYaw();
	data.cameraPitch = cameraController_.GetPitch();
	for (const auto& gimmick : gimmicks_) {
		BinaryManager state;
		gimmick->SaveState(state);
		data.gimmicks[gimmick->GetName()] = state.GetOutputRawData();
	}
	return data.Save();
}

bool SpaceGame::LoadProgress() {
	SpaceSaveData data;
	if (!data.Load()) {
		return false;
	}

	// 壁の移動制限などを先に戻す。後にすると、壁の向こうにいたプレイヤーが押し戻されることがある
	for (const auto& gimmick : gimmicks_) {
		const auto it = data.gimmicks.find(gimmick->GetName());
		if (it == data.gimmicks.end()) {
			continue;	// 保存した後に増えたギミック。最初の状態のまま
		}
		BinaryManager state;
		state.BootRawData(it->second);
		gimmick->LoadState(state);
	}
	player_.Warp(data.playerPosition);
	cameraController_.Warp(player_.GetPosition(), data.cameraYaw, data.cameraPitch);
	return true;
}

void SpaceGame::DrawSaveDataImGui() {
#ifdef USE_IMGUI
	if (ImGui::Checkbox("自動で保存・読み込み", &autoSave_)) {
		SpaceSaveOption::SaveAutoSave(autoSave_);
	}
	ImGui::SetItemTooltip("起動時に読み込み、インタラクトしたときと終了時に保存する。\n切ると、毎回最初から始まり、セーブデータも変わらない");

	if (ImGui::Button("保存")) {
		SaveProgress();
		skipSaveOnExit_ = false;
	}
	ImGui::SameLine();
	ImGui::BeginDisabled(!SpaceSaveData::Exists());
	if (ImGui::Button("読み込み")) {
		LoadProgress();
	}
	ImGui::SameLine();
	if (ImGui::Button("削除")) {
		SpaceSaveData::Delete();
		skipSaveOnExit_ = true;
	}
	ImGui::EndDisabled();
	ImGui::SetItemTooltip("次の起動は最初から始まる。削除した後にインタラクトすると、また保存される");

	ImGui::SeparatorText("押したことがあるか");
	for (const auto& gimmick : gimmicks_) {
		ImGui::Text("%s: %s", gimmick->GetName(), gimmick->WasEverInteracted() ? "ある" : "ない");
	}
#endif
}

SpaceInput SpaceGame::MakeInput() const {
	auto key = keyManager_->GetKeyStates();

	SpaceInput input;
	input.device = keyManager_->GetActiveDevice();

	// ================- 水平移動 -================
	// スティックはデッドゾーン適用後のアナログ量をそのまま使う(一律に長さ1へ正規化しない)
	const Vector2 stick = keyManager_->GetLeftStick();
	if (stick.Length() > 0.0f) {
		input.move = stick;
	} else {
		// キーボードは縦横を合成し、斜めが速くならないよう長さ1へ正規化する
		Vector2 digital = {
			(key[Key::Right] ? 1.0f : 0.0f) - (key[Key::Left] ? 1.0f : 0.0f),
			(key[Key::Up] ? 1.0f : 0.0f) - (key[Key::Down] ? 1.0f : 0.0f)
		};
		if (!MyMath::TryNormalize(digital, input.move)) {
			input.move = { 0.0f, 0.0f };
		}
	}

	// ================- 上昇・下降 -================
	input.vertical = (key[Key::Ascend] ? 1.0f : 0.0f) - (key[Key::Descend] ? 1.0f : 0.0f);

	// ================- 調べる -================
	input.interact = key[Key::Interact];

	// ================- 視点 -================
	input.lookStick = keyManager_->GetRightStick();

	bool mouseLook = true;
	if (cameraController_.GetConfig().mouseLookOnRightClick) {
		mouseLook = engineInput_->GetMouseButtonState()[1] != 0;
	}
#ifdef USE_IMGUI
	// ImGuiのウィンドウを操作している間は視点を動かさない
	if (ImGui::GetIO().WantCaptureMouse) {
		mouseLook = false;
	}
#endif
	if (mouseLook) {
		input.lookMouse = engineInput_->GetMouseMove();
	}

	return input;
}

Vector2 SpaceGame::ToWorldMove(const Vector2& move) const {
	// ヨー0で前 = +Z、右 = +X(左手系)
	const float yaw = cameraController_.GetYaw();
	const Vector2 forward = { std::sin(yaw), std::cos(yaw) };
	const Vector2 right = { std::cos(yaw), -std::sin(yaw) };
	return {
		right.x * move.x + forward.x * move.y,
		right.y * move.x + forward.y * move.y
	};
}

void SpaceGame::UpdateRenderers() {
	// プレイヤー: 描画半径 = config.radius になるようモデルの実寸からスケールする
	{
		const float scale = player_.GetRadius() / playerRenderer_->GetModelRadius();
		ModelInstance& instance = playerInstances_.front();
		instance.world = Matrix::MakeScaleTranslationMatrix(scale, player_.GetPosition());
		instance.color = { 1.0f, 1.0f, 1.0f, 1.0f };
		instance.param = { 0.0f, 0.0f, 0.0f, 0.0f };
		playerRenderer_->SetInstances(playerInstances_);
	}

	// 目印の格子はプレイヤーを中心に並べ直す
	guideGrid_.Update(player_.GetPosition(), cameraController_.GetCamera()->GetPosition());

	// 移動制限の点線(Editorでの変更・グループの切り替えを毎フレーム反映する)
	moveLimit_.UpdateRenderer();
	// エリアトリガーの点線
	areaTrigger_.UpdateRenderer();
}
