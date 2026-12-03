#include "StartPoint.h"
#include <Space/SpaceGame/Common/ConfigFile.h>
#include <Tool/Binary/BinaryManager.h>
#include <algorithm>
#include <exception>
#include <Utility/MatrixFactory.h>
#include <Particle/EmitFunc/PathEmit.h>
#include <imgui/imgui.h>

StartPoint::StartPoint(ParticleSystem* cubeParticle, ICC* icc, BezierEditor* bezierEditor, PathProfileEditor* pathProfileEditor, SHEngine::BufferContainer* parent) {
	// 親のコンテナから子コンテナを作る
	container_ = parent->CreateChild("StartPoint");
	emitter_ = cubeParticle->CreateEmitter(kParticleCount, icc, "StartPoint");

	container_->Create(BufferType::SRV_UAV, sizeof(Vector3), kParticleCount, BufferNum::Single, "RoadPosition");
	container_->Create(BufferType::SRV_UAV, sizeof(Vector3), kParticleCount, BufferNum::Single, "RoadRotation");
	container_->Create(BufferType::SRV_UAV, sizeof(Vector4) / 2, kParticleCount, BufferNum::Single, "RoadColor");
	container_->Create(BufferType::SRV_UAV, sizeof(Vector3), kParticleCount, BufferNum::Single, "WallPosition");
	container_->Create(BufferType::SRV_UAV, sizeof(Vector4) / 2, kParticleCount, BufferNum::Single, "AddColor");
	container_->Create(BufferType::SRV_UAV, sizeof(Vector3), kParticleCount, BufferNum::Single, "WallVelocity");

	wallSizeBuffer_ = container_->Create(BufferType::CBV, sizeof(uint32_t) * 2, 1, BufferNum::MatchSwapChain, "WallSize");
	wallColorBuffer_ = container_->Create(BufferType::CBV, sizeof(Vector4), 1, BufferNum::MatchSwapChain, "WallColor");
	hitConfigBuffer_ = container_->Create(BufferType::CBV, sizeof(HitConfig), 1, BufferNum::MatchSwapChain, "HitConfig");
	
	initializeTrigger_ = emitter_->CreateTrigger("Initialize");
	wallUpdate_ = emitter_->SetUpdateGraph("Wall");
	hitTrigger_ = emitter_->CreateTrigger("Hit");
	brokenTrigger_ = emitter_->CreateTrigger("Broken");
	roadUpdate_ = emitter_->CreateTrigger("Road");

	bezierEditor_ = bezierEditor;
	pathProfileEditor_ = pathProfileEditor;

	LoadData();
	ApplyParentMatrix();
}

void StartPoint::Initialize(SHEngine::TextureManager* textureManager, SHEngine::ModelManager* modelManager) {
	SetupPathEmit(textureManager, modelManager);

	wallSizeBuffer_->CopyBuffer(&data_.wallSize, sizeof(uint32_t) * 2);
	wallColorBuffer_->CopyBuffer(&data_.wallColor, sizeof(Vector4));

	emitter_->Request("Initialize");

#ifndef SH_RELEASE
	textureManager_ = textureManager;
	modelManager_ = modelManager;
#endif
}

void StartPoint::Update() {
#ifndef SH_RELEASE
	const uint32_t pathRevision = bezierEditor_->GetRevision(bezierName_);
	const uint32_t profileRevision = pathProfileEditor_->GetRevision(pathProfileName_);
	if (pathRevision != pathRevision_ || profileRevision != profileRevision_) {
		pathRevision_ = pathRevision;
		profileRevision_ = profileRevision;

		SetupPathEmit(textureManager_, modelManager_);
	}
#endif
}

void StartPoint::Hit(Vector3 playerPosition) {
	data_.hitConfig.hitPosition = playerPosition - data_.emitterPosition;
	hitConfigBuffer_->CopyBuffer(&data_.hitConfig, sizeof(HitConfig));

	emitter_->Request("Hit");
}

void StartPoint::DrawImGui() {
#ifdef USE_IMGUI
	ImGui::DragFloat("Particle Scale", &data_.pathDesc.particleScale, 0.01f, 0.0f, 10.0f);
	if (ImGui::ColorEdit4("Wall Color", &data_.wallColor.x)) {
		wallColorBuffer_->CopyBuffer(&data_.wallColor, sizeof(Vector4));
	}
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

	ImGui::Separator();

	ImGui::DragFloat("Color Radius", &data_.hitConfig.colorRadius, 0.1f, 0.0f, 10.0f);
	ImGui::DragFloat("Stress Radius", &data_.hitConfig.stressRadius, 0.1f, 0.0f);
	ImGui::DragFloat("Stress Ratio", &data_.hitConfig.stressRatio, 0.01f, 0.0f, 1.0f);
	ImGui::DragFloat("Stress Max", &data_.hitConfig.stressMax, 0.01f, 0.0f);
	if (ImGui::Button("Hit")) {
		Hit({});
	}
#endif
}

void StartPoint::ApplyParentMatrix() {
	emitter_->SetParentMatrix(Matrix::MakeTranslationMatrix(data_.emitterPosition));
}

void StartPoint::SetupPathEmit(SHEngine::TextureManager* textureManager, SHEngine::ModelManager* modelManager) {
	const BezierFrameLUT* lut = bezierEditor_->GetLUT(bezierName_);
	const PathProfile* pathProfile = pathProfileEditor_->GetProfile(pathProfileName_);

	if (lut && pathProfile) {
		Particle::PathEmit::SetupPathEmit(initializeTrigger_, container_, *lut, *pathProfile, textureManager, modelManager, data_.pathDesc, &pathDebugInfo_);
	}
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
	manager.Register(wallSize[0]);
	manager.Register(wallSize[1]);
	manager.Register(wallColor);
	manager.Register(emitterPosition);
	manager.Register(pathDesc.particleScale);
	manager.Register(pathDesc.maxAttempts);
	manager.Register(pathDesc.seed);
}

bool StartPoint::Data::Load(BinaryManager& manager) {
	if (!ConfigFile::ReadVersion(manager, kVersion)) {
		return false;
	}
	manager.Reverse(wallSize[0]);
	manager.Reverse(wallSize[1]);
	manager.Reverse(wallColor);
	manager.Reverse(emitterPosition);
	manager.Reverse(pathDesc.particleScale);
	manager.Reverse(pathDesc.maxAttempts);
	manager.Reverse(pathDesc.seed);
	return true;
}

void StartPoint::Data::Validate() {
	const Data defaults{};
	wallSize[0] = ConfigFile::Sanitize(wallSize[0], 0u, 10000u);
	wallSize[1] = ConfigFile::Sanitize(wallSize[1], 0u, 10000u);
	emitterPosition.x = ConfigFile::Sanitize(emitterPosition.x, -1.0e6f, 1.0e6f, 0.0f);
	emitterPosition.y = ConfigFile::Sanitize(emitterPosition.y, -1.0e6f, 1.0e6f, 0.0f);
	emitterPosition.z = ConfigFile::Sanitize(emitterPosition.z, -1.0e6f, 1.0e6f, 0.0f);
	wallColor.x = ConfigFile::Sanitize(wallColor.x, 0.0f, 1.0f, defaults.wallColor.x);
	wallColor.y = ConfigFile::Sanitize(wallColor.y, 0.0f, 1.0f, defaults.wallColor.y);
	wallColor.z = ConfigFile::Sanitize(wallColor.z, 0.0f, 1.0f, defaults.wallColor.z);
	wallColor.w = ConfigFile::Sanitize(wallColor.w, 0.0f, 1.0f, defaults.wallColor.w);
	pathDesc.particleScale = ConfigFile::Sanitize(pathDesc.particleScale, 0.0f, 10.0f, defaults.pathDesc.particleScale);
	pathDesc.maxAttempts = ConfigFile::Sanitize(pathDesc.maxAttempts, 1u, 256u);
}