#include "StartPoint.h"
#include <Tool/Binary/BinaryManager.h>
#include <Tool/GpuProfiler/GpuProfileScope.h>
#include <Assets/Texture/TextureManager.h>
#include <algorithm>
#include <exception>
#include <Utility/MatrixFactory.h>
#include <imgui/imgui.h>
#include <Space/SpaceGame/Common/AreaTriggerNames.h>

StartPoint::StartPoint(ParticleSystem* cubeParticle, ParticleSystem* planeParticle, ParticleSystem* fieldParticle,
	ICC* icc, BezierEditor* bezierEditor, SHEngine::TextureManager* textureManager,
	PathProfileEditor* pathProfileEditor, SHEngine::BufferContainer* parent,
	MoveLimitSystem* moveLimit, AreaTriggerSystem* areaTrigger, InteractAreaSystem* interactArea) {
	// この中で作るエミッターを、GpuProfilerの同じ区間にまとめる
	GpuProfileScope profileScope("StartPoint");

	// 親のコンテナから子コンテナを作る
	container_ = parent->CreateChild("StartPoint");

	wall_ = std::make_unique<StartWall>(cubeParticle, icc, bezierEditor, pathProfileEditor,
		container_, moveLimit, interactArea);
	scenery_ = std::make_unique<StartScenery>(fieldParticle, icc, bezierEditor, pathProfileEditor,
		container_->CreateChild("Scenery"), areaTrigger);

	areaTrigger_ = areaTrigger;
	areaTrigger_->RegisterTrigger(AreaTriggerName::kTitle);

	titleImage_ = std::make_unique<Particle::Image>(planeParticle, textureManager->GetTextureData("Texture/UI/Title.png"), icc);

	LoadData();
}

void StartPoint::Initialize(SHEngine::TextureManager* textureManager, SHEngine::ModelManager* modelManager) {
	wall_->Initialize(textureManager, modelManager);
	scenery_->Initialize(textureManager, modelManager);
}

StartPoint::Event StartPoint::Update(float deltaTime, const Vector3& playerPosition) {
	const Event event = wall_->Update(deltaTime, playerPosition);

	// 橋の周りの演出は、壁が道になっている間だけ動かす
	scenery_->Update(deltaTime, playerPosition, wall_->IsRoad());

	// Title画像の visibility を更新する
	if (areaTrigger_->IsInside(AreaTriggerName::kTitle)) {
		visibility_ = std::min(visibility_ + deltaTime, 1.0f);
	} else {
		visibility_ = std::max(visibility_ - deltaTime, 0.0f);
	}
	titleImage_->SetVisibility(visibility_);
	titleImage_->SetTransform(Matrix::MakeTranslationMatrix(titleImagePosition_));

	return event;
}

void StartPoint::DrawImGui() {
#ifdef USE_IMGUI
	if (ImGui::Button("保存")) {
		SaveData();
	}
	ImGui::SameLine();
	if (ImGui::Button("読み込み")) {
		LoadData();
	}

	if (ImGui::CollapsingHeader("タイトル画像")) {
		ImGui::DragFloat3("Image Position", &titleImagePosition_.x, 0.1f);
		if (titleImageConfig_.DrawImGui()) {
			titleImage_->SetConfig(titleImageConfig_);
		}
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

bool StartPoint::SaveData() const {
	const bool sceneryResult = scenery_->SaveData();

	BinaryManager file;
	wall_->SaveData(file);
	titleImageConfig_.Save(file);
	file.Register(titleImagePosition_);
	try {
		file.Write(kFileName);
	} catch (const std::exception&) {
		return false;
	}
	return sceneryResult;
}

bool StartPoint::LoadData() {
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

		file.Reverse(titleImagePosition_);
	}
	return sceneryResult;
}
