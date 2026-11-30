#include "StartPoint.h"
#include <Space/SpaceGame/Common/ConfigFile.h>
#include <Tool/Binary/BinaryManager.h>
#include <algorithm>
#include <exception>
#include <Utility/MatrixFactory.h>
#include <imgui/imgui.h>

StartPoint::StartPoint(ParticleSystem* cubeParticle, ICC* icc, SHEngine::TextureManager* textureManager, SHEngine::ModelManager* modelManager) {
	// 親(ParticleSystem)のコンテナから子コンテナを作る
	SHEngine::BufferContainer* container = cubeParticle->GetBufferContainer()->CreateChild("StartPoint");
	(void)container;

	emitter_ = cubeParticle->CreateEmitter(kParticleCount, icc, "StartPoint");

	bezierEditor_ = std::make_unique<BezierEditor>();
	pathProfileEditor_ = std::make_unique<PathProfileEditor>(textureManager, modelManager, bezierEditor_.get());

	LoadData();
	ApplyParentMatrix();
}

void StartPoint::DrawImGui() {
#ifdef USE_IMGUI
	ImGui::Begin("StartPoint");
	if (ImGui::DragFloat3("エミッターの位置", &data_.emitterPosition.x, 0.1f)) {
		ApplyParentMatrix();
	}
	if (ImGui::Button("保存")) {
		SaveData();
	}
	ImGui::SameLine();
	if (ImGui::Button("読み込み")) {
		LoadData();
		ApplyParentMatrix();
	}
	ImGui::End();
#endif
}

void StartPoint::ApplyParentMatrix() {
	emitter_->SetParentMatrix(Matrix::MakeTranslationMatrix(data_.emitterPosition));
}

bool StartPoint::SaveData() const {
	BinaryManager file;
	data_.Save(file);
	try {
		file.Write(Data::kFileName);
	} catch (const std::exception&) {
		return false;
	}
	return true;
}

bool StartPoint::LoadData() {
	BinaryManager file;
	if (!file.Boot(Data::kFileName)) {
		return false;
	}

	// 失敗した場合は今の値を維持する
	Data loaded{};
	if (!loaded.Load(file) || file.IsFailed()) {
		return false;
	}
	loaded.Validate();
	data_ = loaded;
	return true;
}

void StartPoint::Data::Save(BinaryManager& manager) const {
	manager.Register(kVersion);
	manager.Register(wallSize);
	manager.Register(emitterPosition);
	manager.Register(pathName);
	manager.Register(profileName);
	manager.Register(pathDesc.particleScale);
	manager.Register(pathDesc.maxAttempts);
	manager.Register(pathDesc.seed);
}

bool StartPoint::Data::Load(BinaryManager& manager) {
	if (!ConfigFile::ReadVersion(manager, kVersion)) {
		return false;
	}
	manager.Reverse(wallSize);
	manager.Reverse(emitterPosition);
	manager.Reverse(pathName);
	manager.Reverse(profileName);
	manager.Reverse(pathDesc.particleScale);
	manager.Reverse(pathDesc.maxAttempts);
	manager.Reverse(pathDesc.seed);
	return true;
}

void StartPoint::Data::Validate() {
	const Data defaults{};
	wallSize = ConfigFile::Sanitize(wallSize, 0.0f, 10000.0f, defaults.wallSize);
	emitterPosition.x = ConfigFile::Sanitize(emitterPosition.x, -1.0e6f, 1.0e6f, 0.0f);
	emitterPosition.y = ConfigFile::Sanitize(emitterPosition.y, -1.0e6f, 1.0e6f, 0.0f);
	emitterPosition.z = ConfigFile::Sanitize(emitterPosition.z, -1.0e6f, 1.0e6f, 0.0f);
	pathDesc.particleScale = ConfigFile::Sanitize(pathDesc.particleScale, 0.0f, 10.0f, defaults.pathDesc.particleScale);
	pathDesc.maxAttempts = ConfigFile::Sanitize(pathDesc.maxAttempts, 1u, 256u);
}
