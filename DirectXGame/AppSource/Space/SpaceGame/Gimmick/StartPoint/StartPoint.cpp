#include "StartPoint.h"
#include <Tool/Binary/BinaryManager.h>
#include <Tool/GpuProfiler/GpuProfileScope.h>
#include <Assets/Texture/TextureManager.h>
#include <algorithm>
#include <exception>
#include <Utility/MatrixFactory.h>
#include <imgui/imgui.h>
#include <Space/SpaceGame/Common/AreaTriggerNames.h>
#include <Space/SpaceGame/Common/InteractAreaNames.h>
#include <Space/SpaceGame/Camera/SpaceCameraController.h>

namespace {
	// 既定の配置(底の中心, 半径, 高さ)。Editorで保存した配置があればそちらを使う
	const CylinderShape kDefaultTutorialArea({ 0.0f, -5.5f, -50.0f }, 22.0f, 24.0f);	// 開始位置の周り
	const CylinderShape kDefaultArea({ 0.0f, -4.5f, -6.0f }, 4.0f, 10.5f);
}

StartPoint::StartPoint(ParticleSystem* cubeParticle, ParticleSystem* planeParticle, ParticleSystem* fieldParticle,
	ICC* icc, BezierEditor* bezierEditor, SHEngine::TextureManager* textureManager,
	PathProfileEditor* pathProfileEditor, SHEngine::BufferContainer* parent,
	MoveLimitSystem* moveLimit, AreaTriggerSystem* areaTrigger)
	: breakSound_("SE/WallBreak.mp3") {
	// この中で作るエミッターを、GpuProfilerの同じ区間にまとめる
	GpuProfileScope profileScope("StartPoint");

	// 親のコンテナから子コンテナを作る
	container_ = parent->CreateChild("StartPoint");

	wall_ = std::make_unique<StartWall>(cubeParticle, icc, bezierEditor, pathProfileEditor,
		container_, moveLimit, &area_);
	scenery_ = std::make_unique<StartScenery>(fieldParticle, icc, bezierEditor, pathProfileEditor,
		container_->CreateChild("Scenery"), areaTrigger);

	areaTrigger_ = areaTrigger;
	areaTrigger_->RegisterTrigger(AreaTriggerName::kTitle);

	titleImage_ = std::make_unique<Particle::Image>(planeParticle, textureManager->GetTextureData("Texture/UI/Title.png"), icc);

	areaTrigger_->RegisterTrigger(AreaTriggerName::kTutorial, kDefaultTutorialArea);
	tutorialMessage_ = std::make_unique<TutorialMessage>(textureManager, planeParticle, icc, areaTrigger_);
	interactMessage_ = std::make_unique<InteractMessage>(textureManager, planeParticle, icc, &area_);

	LoadConfig();
}

void StartPoint::OnInitialize(const GimmickInitContext& context) {
	// 壁の初期化がエリアの状態を変えるので、先に登録する
	area_.Register(context.interactArea, InteractAreaName::kWall, kDefaultArea);
	wall_->Initialize(context.textureManager, context.modelManager);
	scenery_->Initialize(context.textureManager, context.modelManager);
}

void StartPoint::OnInteract(const GimmickUpdateContext& context) {
	switch (wall_->Interact(context.playerPosition)) {
	case StartWall::Event::Hit:
		context.camera.Shake(0.15f, 0.25f, 25.0f);
		break;
	case StartWall::Event::Broken:
		context.camera.Shake(0.6f, 0.8f, 18.0f);
		breakSound_.PlayOneShot();
		break;
	default:
		break;
	}
}

void StartPoint::OnReset([[maybe_unused]] const GimmickUpdateContext& context) {
	wall_->ResetWall();
}

void StartPoint::OnUpdate(const GimmickUpdateContext& context) {
	const float deltaTime = context.deltaTime;
	wall_->Update(deltaTime);

	// 橋の周りの演出は、壁が道になっている間だけ動かす
	scenery_->Update(deltaTime, context.playerPosition, wall_->IsRoad());

	// Title画像の visibility を更新する
	if (areaTrigger_->IsInside(AreaTriggerName::kTitle)) {
		visibility_ = std::min(visibility_ + deltaTime, 1.0f);
	} else {
		visibility_ = std::max(visibility_ - deltaTime, 0.0f);
	}
	titleImage_->SetVisibility(visibility_);
	titleImage_->SetTransform(Matrix::MakeTranslationMatrix(titleImagePosition_));

	tutorialMessage_->Update(deltaTime, context.device);
	interactMessage_->Update(deltaTime, context.device, context.camera.GetYaw());
}

void StartPoint::OnSaveState(BinaryManager& file) const {
	const StartWall::State state = wall_->GetState();
	file.Register(state.isRoad);
	file.Register(state.hitCount);
}

bool StartPoint::OnLoadState(BinaryManager& file) {
	StartWall::State state;
	file.Reverse(state.isRoad);
	file.Reverse(state.hitCount);
	if (file.IsFailed()) {
		return false;
	}
	wall_->RestoreState(state);
	return true;
}

void StartPoint::DrawImGui() {
#ifdef USE_IMGUI
	if (ImGui::Button("保存")) {
		SaveConfig();
	}
	ImGui::SameLine();
	if (ImGui::Button("読み込み")) {
		LoadConfig();
	}

	if (ImGui::CollapsingHeader("タイトル画像")) {
		ImGui::DragFloat3("Image Position", &titleImagePosition_.x, 0.1f);
		if (titleImageConfig_.DrawImGui()) {
			titleImage_->SetConfig(titleImageConfig_);
		}
	}

	if (ImGui::CollapsingHeader("操作説明")) {
		ImGui::PushID("Tutorial");
		tutorialMessage_->DrawImGui();
		ImGui::PopID();
	}

	if (ImGui::CollapsingHeader("ボタンの案内")) {
		ImGui::PushID("InteractMessage");
		interactMessage_->DrawImGui();
		ImGui::PopID();
	}

	if (ImGui::CollapsingHeader("壁", ImGuiTreeNodeFlags_DefaultOpen)) {
		ImGui::PushID("Wall");
		wall_->DrawImGui();
		ImGui::PopID();
	}

	if (ImGui::CollapsingHeader("橋の周り (汽車・地面)")) {
		ImGui::PushID("Scenery");
		scenery_->DrawImGui();
		ImGui::PopID();
	}
#endif
}

void StartPoint::SaveConfig() {
	scenery_->SaveData();

	BinaryManager file;
	wall_->SaveData(file);
	titleImageConfig_.Save(file);
	file.Register(titleImagePosition_);
	tutorialMessage_->SaveData(file);
	interactMessage_->SaveData(file);
	try {
		file.Write(kFileName);
	} catch (const std::exception&) {
		// 保存できなくてもゲームは続ける
	}
}

bool StartPoint::LoadConfig() {
	const bool sceneryResult = scenery_->LoadData();

	BinaryManager file;
	if (!file.Boot(kFileName)) {
		return false;
	}

	// 失敗した場合は今の値を維持する
	if (!wall_->LoadData(file)) {
		return false;
	}
	{
		Particle::Image::Config loaded{};
		loaded.Load(file);
		if (file.IsFailed()) {
			return false;
		}
		titleImageConfig_ = loaded;
		titleImageConfig_.Validate();
		titleImage_->SetConfig(titleImageConfig_);

		file.Reverse(titleImagePosition_);
	}
	// 操作説明が増える前のファイルはここで終わる。そのときは既定値のまま使う
	if (!file.IsEnd() && !tutorialMessage_->LoadData(file)) {
		return false;
	}
	// ボタンの案内も同じ
	if (!file.IsEnd() && !interactMessage_->LoadData(file)) {
		return false;
	}
	return sceneryResult;
}
