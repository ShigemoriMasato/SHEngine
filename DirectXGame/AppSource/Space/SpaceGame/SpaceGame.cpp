#include "SpaceGame.h"
#include <Common/KeyConfig/KeyManager.h>
#include <Tool/ImGui/ImGuiWindowManager.h>
#include <Utility/MatrixFactory.h>
#include <Utility/MyMath.h>
#include <Space/SpaceGame/Zone/Events/TrainZone.h>
#include <Space/SpaceGame/Common/MoveLimitGroups.h>
#include <Space/SpaceGame/Common/AreaTriggerNames.h>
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
	, planeParticle_(kPlaneParticleCount, false, gameContainer_->CreateChild("PlaneParticle")) {
	cubeParticle_.Initialize(computeContext_);
	planeParticle_.Initialize(computeContext_);
	planeParticle_.SetMeshShader("Mesh/Particle/Plane.MS.hlsl");
	const ModelData* sphere = engine_->GetModelManager()->GetModelData(SHEngine::TestModel::Sphere);
	moveLimit_.Initialize(sphere, &player_.GetPosition());
	areaTrigger_.Initialize(sphere, &player_.GetPosition());
	startPoint_ = std::make_unique<StartPoint>(&cubeParticle_, &planeParticle_,
		computeContext_, bezierEditor_, engine_->GetTextureManager(),
		pathProfileEditor_, gameContainer_,
		&moveLimit_, &areaTrigger_);
	cubeParticle_.SetBlendMode(SHEngine::PSO::BlendStateID::Normal);
	planeParticle_.SetBlendMode(SHEngine::PSO::BlendStateID::Normal);
}

SpaceGame::~SpaceGame() {
	SaveConfigs();
}

void SpaceGame::Initialize(const Vector2& screenSize) {
	player_.Initialize();
	cameraController_.Initialize(screenSize, player_.GetPosition());

	// モデルの設定(テスト用の球を白で描く)
	SHEngine::ModelManager* modelManager = engine_->GetModelManager();
	const ModelData* sphere = modelManager->GetModelData(SHEngine::TestModel::Sphere);
	playerRenderer_.Initialize(sphere, 1);
	playerInstances_.resize(1);
	guideGrid_.Initialize(sphere);

	// ゾーン
	ZoneContext zoneContext;
	zoneContext.engine = engine_;
	zoneContext.keyManager = keyManager_;
	zoneContext.imguiManager = imguiManager_;
	zoneContext.player = &player_;
	zoneContext.camera = &cameraController_;
	zoneContext.input = &inputState_;
	zoneManager_.Initialize(zoneContext, sphere, player_.GetPosition());
	RegisterZones();

	// 移動制限
	RegisterMoveLimitGroups();

	// エリアトリガー
	RegisterAreaTriggers();

	cubeParticle_.SetCamera(cameraController_.GetCamera());
	planeParticle_.SetCamera(cameraController_.GetCamera());

	startPoint_->Initialize(engine_->GetTextureManager(), engine_->GetModelManager());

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
		zoneManager_.DrawEditorImGui();
		}, "Zone");
	imguiManager_->Add([&]() {
		moveLimit_.DrawEditorImGui();
		}, "MoveLimit");
	imguiManager_->Add([&]() {
		areaTrigger_.DrawEditorImGui();
		}, "AreaTrigger");
	imguiManager_->Add([&]() {
		startPoint_->DrawImGui();
		}, "StartPoint");
	imguiManager_->PopGroup();
}

void SpaceGame::RegisterZones() {
	SpaceZoneLayout train;
	train.position = { -20.0f, -2.0f, 30.0f };
	train.radius = 5.0f;
	train.height = 6.0f;
	train.cooldown = 3.0f;
	zoneManager_.AddZone<TrainZone>("Train", train);
}

void SpaceGame::RegisterMoveLimitGroups() {
	moveLimit_.RegisterGroup(MoveLimitGroup::kStage, true);
}

void SpaceGame::RegisterAreaTriggers() {
	areaTrigger_.RegisterTrigger(AreaTriggerName::kTitle);
}

void SpaceGame::Update(float deltaTime) {
	inputState_ = MakeInput();

	if (keyManager_->GetKeyStates()[Key::Debug2]) {
		cameraController_.SwapDebugCamera();
	}

	// 移動方向は「現在のカメラの向き」基準にする(前フレームのカメラで決め、その後カメラを更新する)
	// ゾーンのイベントがプレイヤー操作を奪っている間は移動入力を0にする(速度は減衰して止まる)
	Vector2 moveWorld = ToWorldMove(inputState_.move);
	float vertical = inputState_.vertical;
	if (zoneManager_.TakesPlayerControl()) {
		moveWorld = { 0.0f, 0.0f };
		vertical = 0.0f;
	}
	player_.Update(deltaTime, moveWorld, vertical);
	// 移動の直後に移動制限で位置を補正する
	player_.SetPosition(moveLimit_.Resolve(player_.GetPosition(), player_.GetRadius()));
	// 位置が確定したので、どのエリアにいるかを判定する
	areaTrigger_.Update();

	// スタート地点の壁: 近くでインタラクトすると衝撃が入り、hitsToBreak 回で壊れる
	const bool interactWall = inputState_.interact && !zoneManager_.TakesPlayerControl();
	switch (startPoint_->Update(deltaTime, player_.GetPosition(), interactWall)) {
	case StartPoint::Event::Hit:
		cameraController_.Shake(kWallHitShake.amplitude, kWallHitShake.duration, kWallHitShake.frequency);
		break;
	case StartPoint::Event::Broken:
		cameraController_.Shake(kWallBreakShake.amplitude, kWallBreakShake.duration, kWallBreakShake.frequency);
		break;
	default:
		break;
	}

	cameraController_.Update(deltaTime, player_.GetPosition(), inputState_);

	// プレイヤー移動の後に判定する。Interactしたフレームはイベントの開始だけ行う
	zoneManager_.Update(deltaTime, inputState_);

	// パーティクル(Requestされたグラフ -> UpdateGraph の順に Compute へ積む)
	cubeParticle_.Update(computeContext_);
	planeParticle_.Update(computeContext_);
	cubeParticle_.SetCamera(cameraController_.GetCamera());
	planeParticle_.SetCamera(cameraController_.GetCamera());

	UpdateRenderers();
}

void SpaceGame::DrawParticle() {
	cubeParticle_.Draw(directContext_);
	planeParticle_.Draw(directContext_);
}

void SpaceGame::Draw() {
	const Camera* camera = cameraController_.GetCamera();

	guideGrid_.Draw(directContext_, camera);
	zoneManager_.Draw(directContext_, camera);
	moveLimit_.Draw(directContext_, camera);
	areaTrigger_.Draw(directContext_, camera);
	playerRenderer_.Draw(directContext_, camera);
}

void SpaceGame::DrawViewportImGui() {
	zoneManager_.DrawGizmo(cameraController_.GetCamera());
	moveLimit_.DrawGizmo(cameraController_.GetCamera());
	areaTrigger_.DrawGizmo(cameraController_.GetCamera());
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
	zoneManager_.DrawImGui();
}

InputDevice SpaceGame::GetActiveDevice() const {
	return keyManager_->GetActiveDevice();
}

void SpaceGame::SaveConfigs() const {
	// 調整値だけを保存する(実行中状態は保存しない)。初回はファイルが既定値で作られる
	player_.SaveConfig();
	cameraController_.SaveConfig();
	zoneManager_.Save();
	moveLimit_.Save();
	areaTrigger_.Save();
	if (startPoint_) {
		startPoint_->SaveData();
	}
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
		const float scale = player_.GetRadius() / playerRenderer_.GetModelRadius();
		ModelInstance& instance = playerInstances_.front();
		instance.world = Matrix::MakeScaleTranslationMatrix(scale, player_.GetPosition());
		instance.color = { 1.0f, 1.0f, 1.0f, 1.0f };
		instance.param = { 0.0f, 0.0f, 0.0f, 0.0f };
		playerRenderer_.SetInstances(playerInstances_);
	}

	// 目印の格子はプレイヤーを中心に並べ直す
	guideGrid_.Update(player_.GetPosition());

	// 移動制限の点線(Editorでの変更・グループの切り替えを毎フレーム反映する)
	moveLimit_.UpdateRenderer();
	// エリアトリガーの点線
	areaTrigger_.UpdateRenderer();
}
