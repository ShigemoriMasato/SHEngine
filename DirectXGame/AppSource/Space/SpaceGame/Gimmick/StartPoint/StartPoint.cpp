#include "StartPoint.h"
#include <Tool/Binary/ConfigFile.h>
#include <Tool/Binary/BinaryManager.h>
#include <Assets/Texture/TextureManager.h>
#include <algorithm>
#include <cmath>
#include <exception>
#include <Utility/MatrixFactory.h>
#include <Particle/EmitFunc/PathEmit.h>
#include <imgui/imgui.h>
#include <Space/SpaceGame/Common/MoveLimitGroups.h>
#include <Space/SpaceGame/Common/AreaTriggerNames.h>

StartPoint::StartPoint(ParticleSystem* cubeParticle, ParticleSystem* planeParticle,
	ICC* icc, BezierEditor* bezierEditor, SHEngine::TextureManager* textureManager,
	PathProfileEditor* pathProfileEditor, SHEngine::BufferContainer* parent,
	MoveLimitSystem* moveLimit, AreaTriggerSystem* areaTrigger) {
	// 親のコンテナから子コンテナを作る
	container_ = parent->CreateChild("StartPoint");
	emitter_ = cubeParticle->CreateEmitter(kParticleCount, icc, "StartPoint");

	roadPositionBuffer_ = container_->Create(BufferType::SRV_UAV, sizeof(Vector3), kParticleCount, BufferNum::Single, "RoadPosition");
	roadRotationBuffer_ = container_->Create(BufferType::SRV_UAV, sizeof(Vector3), kParticleCount, BufferNum::Single, "RoadRotation");
	roadColorBuffer_ = container_->Create(BufferType::SRV_UAV, sizeof(Vector4) / 2, kParticleCount, BufferNum::Single, "RoadColor");
	container_->Create(BufferType::SRV_UAV, sizeof(Vector3), kParticleCount, BufferNum::Single, "WallPosition");
	addColorBuffer_ = container_->Create(BufferType::SRV_UAV, sizeof(Vector4) / 2, kParticleCount, BufferNum::Single, "AddColor");
	wallVelocityBuffer_ = container_->Create(BufferType::SRV_UAV, sizeof(Vector3), kParticleCount, BufferNum::Single, "WallVelocity");
	wallLooseBuffer_ = container_->Create(BufferType::SRV_UAV, sizeof(float), kParticleCount, BufferNum::Single, "WallLoose");

	wallSizeBuffer_ = container_->Create(BufferType::CBV, sizeof(uint32_t) * 2, 1, BufferNum::MatchSwapChain, "WallSize");
	wallColorBuffer_ = container_->Create(BufferType::CBV, sizeof(Vector4), 1, BufferNum::MatchSwapChain, "WallColor");
	hitConfigBuffer_ = container_->Create(BufferType::CBV, sizeof(HitConfig), 1, BufferNum::MatchSwapChain, "HitConfig");
	breakStateBuffer_ = container_->Create(BufferType::CBV, sizeof(BreakGPUState), 1, BufferNum::MatchSwapChain, "BreakState");

	initializeTrigger_ = emitter_->CreateTrigger("Initialize");
	// 旧来の壁の更新グラフ。毎フレームの更新は BreakUpdate に置き換えた
	wallUpdate_ = emitter_->CreateTrigger("Wall");
	hitTrigger_ = emitter_->CreateTrigger("Hit");
	brokenTrigger_ = emitter_->CreateTrigger("Broken");
	roadUpdate_ = emitter_->CreateTrigger("Road");
	breakResetTrigger_ = emitter_->CreateTrigger("BreakReset");
	breakInteractTrigger_ = emitter_->CreateTrigger("BreakInteract");
	breakUpdateTrigger_ = emitter_->SetUpdateGraph("BreakUpdate");

	moveLimit_ = moveLimit;
	moveLimit_->RegisterGroup(MoveLimitGroup::kStartPoint, true);

	areaTrigger_ = areaTrigger;
	areaTrigger_->RegisterTrigger(AreaTriggerName::kTitle);

	titleImage_ = std::make_unique<Particle::Image>(planeParticle, textureManager->GetTextureData("Texture/UI/Title.png"), icc);

	bezierEditor_ = bezierEditor;
	pathProfileEditor_ = pathProfileEditor;

	LoadData();
	ApplyParentMatrix();
	SetupBreakGraphs();
}

void StartPoint::SetupBreakGraphs() {
	using Type = SHEngine::SlotRequest::Type;
	const std::string shaderDir = "Particle/ForGame/StartPoint/";

	SHEngine::GPUBuffer* velocity = wallVelocityBuffer_;
	SHEngine::GPUBuffer* addColor = addColorBuffer_;
	SHEngine::GPUBuffer* loose = wallLooseBuffer_;

	// 4本とも b1: BreakState / u4: velocity / u5: addColor / u6: loose (BreakCommon.hlsli)
	auto setup = [&](SHEngine::ComputeTrigger* trigger, const std::string& shader) -> SHEngine::GraphNodeID {
		trigger->Bind("BreakState", breakStateBuffer_);
		trigger->Bind("WallVelocity", velocity);
		trigger->Bind("AddColor", addColor);
		trigger->Bind("WallLoose", loose);

		SHEngine::ComputeGraph* graph = trigger->GetGraph();
		if (!graph || !graph->HasNoDispatch()) {
			// 保存されたグラフがあればそれを使う
			return SHEngine::kInvalidNodeID;
		}
		const SHEngine::GraphNodeID id = graph->AppendDispatch(shaderDir + shader, "Particles");
		graph->ConnectArgument(id, Type::CBV, 1, "BreakState");
		graph->ConnectArgument(id, Type::UAV, 4, "WallVelocity");
		graph->ConnectArgument(id, Type::UAV, 5, "AddColor");
		graph->ConnectArgument(id, Type::UAV, 6, "WallLoose");
		return id;
	};

	setup(breakResetTrigger_, "WallReset.CS.hlsl");
	setup(breakInteractTrigger_, "WallInteract.CS.hlsl");
	setup(brokenTrigger_, "WallExplode.CS.hlsl");

	// 更新は壁の色と道の座標も使う
	breakUpdateTrigger_->Bind("WallColor", wallColorBuffer_);
	breakUpdateTrigger_->Bind("RoadPosition", roadPositionBuffer_);
	breakUpdateTrigger_->Bind("RoadRotation", roadRotationBuffer_);
	breakUpdateTrigger_->Bind("RoadColor", roadColorBuffer_);
	const SHEngine::GraphNodeID updateID = setup(breakUpdateTrigger_, "BreakUpdate.CS.hlsl");
	if (updateID != SHEngine::kInvalidNodeID) {
		SHEngine::ComputeGraph* graph = breakUpdateTrigger_->GetGraph();
		graph->ConnectArgument(updateID, Type::CBV, 2, "WallColor");
		graph->ConnectArgument(updateID, Type::SRV, 1, "RoadPosition");
		graph->ConnectArgument(updateID, Type::SRV, 2, "RoadRotation");
		graph->ConnectArgument(updateID, Type::SRV, 3, "RoadColor");
		graph->ConnectArgument(updateID, Type::Texture, 4, "WallNoise");
	}
}

void StartPoint::Initialize(SHEngine::TextureManager* textureManager, SHEngine::ModelManager* modelManager) {
	SetupPathEmit(textureManager, modelManager);
	// 壁のムラ
	breakUpdateTrigger_->Bind("WallNoise", textureManager->GetTextureData("Texture/noise0.png"));

	wallSizeBuffer_->CopyBuffer(&data_.wallSize, sizeof(uint32_t) * 2);
	wallColorBuffer_->CopyBuffer(&data_.wallColor, sizeof(Vector4));

	ResetWall();

#ifndef SH_RELEASE
	textureManager_ = textureManager;
	modelManager_ = modelManager;
#endif
}

void StartPoint::ResetWall() {
	phase_ = Phase::Wall;
	hitCount_ = 0;
	phaseTime_ = 0.0f;

	// 壊したときに無効にした移動制限を戻す
	moveLimit_->SetGroupEnabled(MoveLimitGroup::kStartPoint, true);

	// Initialize (壁と道の座標) -> BreakReset (速度・ほぐれ・光) の順に実行される
	emitter_->Request("Initialize");
	emitter_->Request("BreakReset");
	// 状態は次の Update で GPU へ送る (同じフレームで二重に書き込まない)
}

StartPoint::Event StartPoint::Update(float deltaTime, const Vector3& playerPosition, bool interact) {
#ifndef SH_RELEASE
	const uint32_t pathRevision = bezierEditor_->GetRevision(bezierName_);
	const uint32_t profileRevision = pathProfileEditor_->GetRevision(pathProfileName_);
	if (pathRevision != pathRevision_ || profileRevision != profileRevision_) {
		pathRevision_ = pathRevision;
		profileRevision_ = profileRevision;

		SetupPathEmit(textureManager_, modelManager_);
	}
#endif

	time_ += deltaTime;
	phaseTime_ += deltaTime;

	Event event = Event::None;
	if (interact && CanInteract(playerPosition)) {
		event = Interact(playerPosition);
	}

	// 壊れてから brokenDuration 秒後に、道の座標へ補完し始める
	if (phase_ == Phase::Broken && phaseTime_ >= data_.breakConfig.brokenDuration) {
		phase_ = Phase::Road;
		phaseTime_ = 0.0f;
	}

	// Request したグラフ・毎フレームの更新は、この後の ParticleSystem::Update で実行される
	UploadBreakState(deltaTime);

	// Title画像の visibility を更新する
	if (areaTrigger_->IsInside(AreaTriggerName::kTitle)) {
		visibility = std::min(visibility + deltaTime, 1.0f);
	} else {
		visibility = std::max(visibility - deltaTime, 0.0f);
	}
	titleImage_->SetVisibility(visibility);

	titleImage_->SetTransform(Matrix::MakeTranslationMatrix(titleImagePosition_));

	return event;
}

bool StartPoint::CanInteract(const Vector3& playerPosition) const {
	if (phase_ != Phase::Wall) {
		return false;
	}

	// 壁(エミッターのローカルの XY 平面上の長方形)までの最短距離
	const Vector3 local = playerPosition - data_.emitterPosition;
	const Vector2 halfSize = GetWallHalfSize();
	const float dx = local.x - std::clamp(local.x, -halfSize.x, halfSize.x);
	const float dy = local.y - std::clamp(local.y, -halfSize.y, halfSize.y);
	const float distanceSq = dx * dx + dy * dy + local.z * local.z;
	const float range = data_.breakConfig.interactRange;
	return distanceSq <= range * range;
}

StartPoint::Event StartPoint::Interact(const Vector3& playerPosition) {
	if (phase_ != Phase::Wall) {
		return Event::None;
	}

	// 衝撃の中心は、プレイヤーに一番近い壁上の点 (z はプレイヤー側へ少しだけ寄せる。押し出す向きに使う)
	const Vector3 local = playerPosition - data_.emitterPosition;
	const Vector2 halfSize = GetWallHalfSize();
	lastHitPosition_ = {
		std::clamp(local.x, -halfSize.x, halfSize.x),
		std::clamp(local.y, -halfSize.y, halfSize.y),
		local.z >= 0.0f ? 0.01f : -0.01f
	};

	++hitCount_;
	emitter_->Request("BreakInteract");

	if (hitCount_ < data_.breakConfig.hitsToBreak) {
		return Event::Hit;
	}

	// 完全に破壊: 全ての粒を吹き飛ばす
	moveLimit_->SetGroupEnabled(MoveLimitGroup::kStartPoint, false);
	phase_ = Phase::Broken;
	phaseTime_ = 0.0f;
	emitter_->Request("Broken");
	return Event::Broken;
}

Vector2 StartPoint::GetWallHalfSize() const {
	// WallInitialize と同じ: 壁の大きさ = wallSize * particleScale
	const float scale = data_.pathDesc.particleScale;
	return {
		float(data_.wallSize[0]) * scale * 0.5f,
		float(data_.wallSize[1]) * scale * 0.5f
	};
}

void StartPoint::UploadBreakState(float deltaTime) {
	const BreakConfig& config = data_.breakConfig;

	BreakGPUState state{};
	state.hitPosition = lastHitPosition_;
	state.deltaTime = deltaTime;
	state.phase = uint32_t(phase_);
	state.hitCount = hitCount_;
	state.phaseTime = phaseTime_;
	state.particleScale = data_.pathDesc.particleScale;
	state.wallSize[0] = data_.wallSize[0];
	state.wallSize[1] = data_.wallSize[1];
	state.time = time_;
	state.shockRadius = config.shockRadius;
	state.shockStrength = config.shockStrength;
	state.loosenDepth = config.loosenDepth;
	state.loosenSpeed = config.loosenSpeed;
	state.explodeStrength = config.explodeStrength;
	state.springSharpness = config.springSharpness;
	state.looseDrag = config.looseDrag;
	state.brokenDrag = config.brokenDrag;
	state.roadSharpness = config.roadSharpness;
	state.roadStagger = config.roadStagger;
	state.roadBlendTime = config.roadBlendTime;
	breakStateBuffer_->CopyBuffer(&state, sizeof(state));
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

	ImGui::DragFloat3("Image Position", &titleImagePosition_.x, 0.1f);
	if (titleImageConfig_.DrawImGui()) {
		titleImage_->SetConfig(titleImageConfig_);
	}

	ImGui::Separator();

	ImGui::DragFloat("Color Radius", &data_.hitConfig.colorRadius, 0.1f, 0.0f, 10.0f);
	ImGui::DragFloat("Stress Radius", &data_.hitConfig.stressRadius, 0.1f, 0.0f);
	ImGui::DragFloat("Stress Ratio", &data_.hitConfig.stressRatio, 0.01f, 0.0f, 1.0f);
	ImGui::DragFloat("Stress Max", &data_.hitConfig.stressMax, 0.01f, 0.0f);
	if (ImGui::Button("Hit")) {
		Hit({});
	}

	ImGui::SeparatorText("壁の破壊");
	{
		static const char* kPhaseNames[] = { "Wall", "Broken", "Road" };
		ImGui::Text("Phase: %s  Hit: %u / %u  Time: %.2f", kPhaseNames[uint32_t(phase_)], hitCount_, data_.breakConfig.hitsToBreak, phaseTime_);

		BreakConfig& config = data_.breakConfig;
		ImGui::DragFloat("インタラクト距離", &config.interactRange, 0.1f, 0.0f, 1000.0f);
		int hitsToBreak = int(config.hitsToBreak);
		if (ImGui::SliderInt("壊れるまでの回数", &hitsToBreak, 1, 10)) {
			config.hitsToBreak = uint32_t(hitsToBreak);
		}
		ImGui::DragFloat("道へ補完するまで[秒]", &config.brokenDuration, 0.01f, 0.0f, 10.0f);
		ImGui::DragFloat("衝撃の半径", &config.shockRadius, 0.1f, 0.0f, 1000.0f);
		ImGui::DragFloat("衝撃の強さ", &config.shockStrength, 0.01f, 0.0f, 100.0f);
		ImGui::DragFloat("ほぐれる深さ", &config.loosenDepth, 0.005f, 0.0f, 1.0f);
		ImGui::DragFloat("ほぐれた粒の初速", &config.loosenSpeed, 0.01f, 0.0f, 100.0f);
		ImGui::DragFloat("破壊の初速", &config.explodeStrength, 0.1f, 0.0f, 1000.0f);
		ImGui::DragFloat("戻る速さ", &config.springSharpness, 0.1f, 0.0f, 100.0f);
		ImGui::DragFloat("ほぐれた粒の減速", &config.looseDrag, 0.01f, 0.0f, 100.0f);
		ImGui::DragFloat("吹き飛んだ粒の減速", &config.brokenDrag, 0.01f, 0.0f, 100.0f);
		ImGui::DragFloat("道へ補完する速さ", &config.roadSharpness, 0.1f, 0.0f, 100.0f);
		ImGui::DragFloat("補完開始のばらつき[秒]", &config.roadStagger, 0.01f, 0.0f, 10.0f);
		ImGui::DragFloat("補完が最大になるまで[秒]", &config.roadBlendTime, 0.01f, 0.0f, 10.0f);

		// プレイヤーが壁の正面(-Z側)からインタラクトしたことにする
		if (ImGui::Button("インタラクト(壁の正面)")) {
			Interact(data_.emitterPosition + Vector3{ 0.0f, 0.0f, -1.0f });
		}
		ImGui::SameLine();
		if (ImGui::Button("壁をリセット")) {
			ResetWall();
		}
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
	titleImageConfig_.Save(file);
	file.Register(titleImagePosition_);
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
	{
		Data loaded{};
		if (!loaded.Load(file) || file.IsFailed()) {
			return false;
		}
		loaded.Validate();
		data_ = loaded;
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

	// v2
	manager.Register(breakConfig.interactRange);
	manager.Register(breakConfig.hitsToBreak);
	manager.Register(breakConfig.brokenDuration);
	manager.Register(breakConfig.shockRadius);
	manager.Register(breakConfig.shockStrength);
	manager.Register(breakConfig.loosenDepth);
	manager.Register(breakConfig.loosenSpeed);
	manager.Register(breakConfig.explodeStrength);
	manager.Register(breakConfig.springSharpness);
	manager.Register(breakConfig.looseDrag);
	manager.Register(breakConfig.brokenDrag);
	manager.Register(breakConfig.roadSharpness);
	manager.Register(breakConfig.roadStagger);
	manager.Register(breakConfig.roadBlendTime);
}

bool StartPoint::Data::Load(BinaryManager& manager) {
	uint32_t version = 0;
	if (!ConfigFile::ReadVersion(manager, 1, kVersion, version)) {
		return false;
	}
	manager.Reverse(wallSize[0]);
	manager.Reverse(wallSize[1]);
	manager.Reverse(wallColor);
	manager.Reverse(emitterPosition);
	manager.Reverse(pathDesc.particleScale);
	manager.Reverse(pathDesc.maxAttempts);
	manager.Reverse(pathDesc.seed);

	// v1 には breakConfig が無いので既定値のまま
	if (version >= 2) {
		manager.Reverse(breakConfig.interactRange);
		manager.Reverse(breakConfig.hitsToBreak);
		manager.Reverse(breakConfig.brokenDuration);
		manager.Reverse(breakConfig.shockRadius);
		manager.Reverse(breakConfig.shockStrength);
		manager.Reverse(breakConfig.loosenDepth);
		manager.Reverse(breakConfig.loosenSpeed);
		manager.Reverse(breakConfig.explodeStrength);
		manager.Reverse(breakConfig.springSharpness);
		manager.Reverse(breakConfig.looseDrag);
		manager.Reverse(breakConfig.brokenDrag);
		manager.Reverse(breakConfig.roadSharpness);
		manager.Reverse(breakConfig.roadStagger);
		manager.Reverse(breakConfig.roadBlendTime);
	}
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

	BreakConfig& b = breakConfig;
	const BreakConfig& d = defaults.breakConfig;
	b.interactRange = ConfigFile::Sanitize(b.interactRange, 0.0f, 1000.0f, d.interactRange);
	b.hitsToBreak = ConfigFile::Sanitize(b.hitsToBreak, 1u, 10u);
	b.brokenDuration = ConfigFile::Sanitize(b.brokenDuration, 0.0f, 10.0f, d.brokenDuration);
	b.shockRadius = ConfigFile::Sanitize(b.shockRadius, 0.0f, 1000.0f, d.shockRadius);
	b.shockStrength = ConfigFile::Sanitize(b.shockStrength, 0.0f, 100.0f, d.shockStrength);
	b.loosenDepth = ConfigFile::Sanitize(b.loosenDepth, 0.0f, 1.0f, d.loosenDepth);
	b.loosenSpeed = ConfigFile::Sanitize(b.loosenSpeed, 0.0f, 100.0f, d.loosenSpeed);
	b.explodeStrength = ConfigFile::Sanitize(b.explodeStrength, 0.0f, 1000.0f, d.explodeStrength);
	b.springSharpness = ConfigFile::Sanitize(b.springSharpness, 0.0f, 100.0f, d.springSharpness);
	b.looseDrag = ConfigFile::Sanitize(b.looseDrag, 0.0f, 100.0f, d.looseDrag);
	b.brokenDrag = ConfigFile::Sanitize(b.brokenDrag, 0.0f, 100.0f, d.brokenDrag);
	b.roadSharpness = ConfigFile::Sanitize(b.roadSharpness, 0.0f, 100.0f, d.roadSharpness);
	b.roadStagger = ConfigFile::Sanitize(b.roadStagger, 0.0f, 10.0f, d.roadStagger);
	b.roadBlendTime = ConfigFile::Sanitize(b.roadBlendTime, 0.0f, 10.0f, d.roadBlendTime);
}