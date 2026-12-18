#include "StartScenery.h"
#include <Tool/Binary/ConfigFile.h>
#include <Tool/Binary/BinaryManager.h>
#include <Assets/Model/ModelManager.h>
#include <Particle/EmitFunc/InnerModel.h>
#include <Utility/MatrixFactory.h>
#include <Space/SpaceGame/Common/AreaTriggerNames.h>
#include <imgui/imgui.h>
#include <algorithm>
#include <exception>
#include <numbers>

StartScenery::StartScenery(ParticleSystem* particle, ICC* icc,
	BezierEditor* bezierEditor, PathProfileEditor* pathProfileEditor,
	SHEngine::BufferContainer* container, AreaTriggerSystem* areaTrigger)
	: areaTrigger_(areaTrigger)
	, bezierEditor_(bezierEditor)
	, pathProfileEditor_(pathProfileEditor)
	, container_(container) {

	// 線路
	railEmitter_ = particle->CreateEmitter(kRailParticleCount, icc, "StartTrainRail");
	railTrigger_ = railEmitter_->CreateTrigger("Initialize");

	// 汽車 (車両ごとに親行列を変えるので、エミッターを分ける。グラフは同じ名前で共有する)
	for (uint32_t i = 0; i < kMaxCarCount; ++i) {
		carEmitters_[i] = particle->CreateEmitter(kCarParticleCount, icc, "StartTrainCar");
		carTriggers_[i] = carEmitters_[i]->CreateTrigger("InnerModel");
	}

	// 地面
	fieldEmitter_ = particle->CreateEmitter(int(kFieldParticleCount), icc, "StartField");
	fieldTrigger_ = fieldEmitter_->CreateTrigger("Initialize");

	// このシステムのプール全体 (線路・汽車・地面) が波打つ
	wave_ = std::make_unique<ParticleWave>(particle, ParticleWave::Shape::Quad);

	areaTrigger_->RegisterTrigger(AreaTriggerName::kStartTrain);

	follower_.SetPath(bezierEditor_, bezierName_);
	// 調整値は StartPoint::LoadData で読み込む
}

void StartScenery::Initialize(SHEngine::TextureManager* textureManager, SHEngine::ModelManager* modelManager) {
	textureManager_ = textureManager;
	modelManager_ = modelManager;

	pathRevision_ = bezierEditor_->GetRevision(bezierName_);
	profileRevision_ = pathProfileEditor_->GetRevision(pathProfileName_);

	SetupRailEmit();
	SetupTrainEmit();
	SetupFieldEmit();

	inside_ = false;
	follower_.Reset();
	wave_->Reset();
	ApplyMatrices();
}

void StartScenery::Update(float deltaTime, const Vector3& playerPosition, bool active) {
#ifndef SH_RELEASE
	// 曲線・部品構成を編集したら線路を並べ直す
	const uint32_t pathRevision = bezierEditor_->GetRevision(bezierName_);
	const uint32_t profileRevision = pathProfileEditor_->GetRevision(pathProfileName_);
	if (pathRevision != pathRevision_ || profileRevision != profileRevision_) {
		pathRevision_ = pathRevision;
		profileRevision_ = profileRevision;
		SetupRailEmit();
	}
#endif

	const bool inside = active && areaTrigger_->IsInside(AreaTriggerName::kStartTrain);
	if (inside && !inside_) {
		// 狭まりきっていれば、入った位置から広げ直す (途中なら中心は動かさない)
		if (wave_->IsEmpty()) {
			wave_->SetOrigin(playerPosition);
		}
		wave_->Expand();
		follower_.Play();
	} else if (!inside && inside_) {
		wave_->Shrink();
		follower_.Stop();
	}
	inside_ = inside;

	wave_->SetConfig(data_.wave);
	wave_->Update(deltaTime);

	follower_.SetConfig(data_.train.follower);
	follower_.Update(deltaTime);

	ApplyMatrices();
}

void StartScenery::ApplyMatrices() {
	const Matrix4x4 railMatrix = Matrix::MakeTranslationMatrix(data_.railPosition);
	railEmitter_->SetParentMatrix(railMatrix);

	const TrainConfig& train = data_.train;
	// 車両のローカル: スケール -> (前後反転) -> 曲線から持ち上げる -> 曲線のフレーム -> 線路の位置
	// モデルは読み込み時 (aiProcess_MakeLeftHanded) に Z が反転するため、前後が逆になるモデルは flipForward で Y 軸まわりに 180 度回す
	Matrix4x4 local = Matrix::MakeScaleMatrix({ train.carScale, train.carScale, train.carScale });
	if (train.flipForward) {
		local = local * Matrix::MakeRotationYMatrix(std::numbers::pi_v<float>);
	}
	local = local * Matrix::MakeTranslationMatrix({ 0.0f, train.carHeight, 0.0f });
	const Matrix4x4 hidden = Matrix::MakeScaleMatrix({ 0.0f, 0.0f, 0.0f });

	for (uint32_t i = 0; i < kMaxCarCount; ++i) {
		if (i >= train.carCount || !follower_.HasPath()) {
			carEmitters_[i]->SetParentMatrix(hidden);
			continue;
		}
		// 先頭が距離 0、後ろの車両ほど後ろへずらす
		const float offset = -train.carSpacing * float(i);
		carEmitters_[i]->SetParentMatrix(local * follower_.GetMatrix(offset) * railMatrix);
	}
}

void StartScenery::SetupRailEmit() {
	const BezierFrameLUT* lut = bezierEditor_->GetLUT(bezierName_);
	const PathProfile* profile = pathProfileEditor_->GetProfile(pathProfileName_);
	if (!lut || !profile) {
		return;
	}
	if (Particle::PathEmit::SetupPathEmit(railTrigger_, container_, *lut, *profile,
		textureManager_, modelManager_, data_.railDesc, &railInfo_)) {
		railEmitter_->Request("Initialize");
	}
}

void StartScenery::SetupFieldEmit() {
	if (Particle::FieldEmit::SetupFieldEmit(fieldTrigger_, container_, data_.fieldDesc, &fieldInfo_)) {
		fieldEmitter_->Request("Initialize");
	}
}

void StartScenery::SetupTrainEmit() {
	if (!modelManager_) {
		return;
	}
	const TrainConfig& train = data_.train;
	const ModelData* model = train.modelName.empty()
		? modelManager_->GetModelData(SHEngine::TestModel::Cube)
		: modelManager_->GetModelData(train.modelName);
	if (!model) {
		return;
	}
	for (uint32_t i = 0; i < kMaxCarCount; ++i) {
		if (Particle::InnerModel::EmitInnerModel(carTriggers_[i], container_, 0, model, train.particleScale, train.color)) {
			carEmitters_[i]->Request("InnerModel");
		}
	}
}

void StartScenery::DrawImGui() {
#ifdef USE_IMGUI
	if (ImGui::Button("保存")) {
		SaveData();
	}
	ImGui::SameLine();
	if (ImGui::Button("読み込み")) {
		LoadData();
	}
	ImGui::Text("エリア: %s", inside_ ? "中" : "外");

	ImGui::SeparatorText("線路");
	ImGui::DragFloat3("線路の位置", &data_.railPosition.x, 0.1f);
	bool railChanged = false;
	railChanged |= ImGui::DragFloat("線路の粒のスケール", &data_.railDesc.particleScale, 0.001f, 0.0f, 10.0f);
	if (railChanged || ImGui::Button("線路を並べ直す")) {
		SetupRailEmit();
	}
	ImGui::Text("粒: %u / %u%s", railInfo_.continuousCount + railInfo_.periodicCount, railInfo_.capacity,
		railInfo_.truncated ? " (足りない)" : "");

	ImGui::SeparatorText("汽車");
	{
		TrainConfig& train = data_.train;
		bool trainChanged = false;
		if (ImGui::BeginCombo("モデル", train.modelName.empty() ? "(立方体)" : train.modelName.c_str())) {
			if (ImGui::Selectable("(立方体)", train.modelName.empty())) {
				train.modelName.clear();
				trainChanged = true;
			}
			for (const std::string& name : SHEngine::ModelManager::SearchModelNames()) {
				if (ImGui::Selectable(name.c_str(), name == train.modelName)) {
					train.modelName = name;
					trainChanged = true;
				}
			}
			ImGui::EndCombo();
		}
		int carCount = int(train.carCount);
		if (ImGui::SliderInt("車両の数", &carCount, 0, int(kMaxCarCount))) {
			train.carCount = uint32_t(carCount);
		}
		ImGui::DragFloat("車両の間隔", &train.carSpacing, 0.05f, 0.0f, 1000.0f);
		ImGui::DragFloat("車両のスケール", &train.carScale, 0.01f, 0.0f, 100.0f);
		ImGui::DragFloat("車両の高さ", &train.carHeight, 0.01f, -100.0f, 100.0f);
		ImGui::Checkbox("モデルの前後を反転", &train.flipForward);
		ImGui::SetItemTooltip("汽車が後ろ向きに走るときにチェックする");
		trainChanged |= ImGui::DragFloat("車両の粒のスケール", &train.particleScale, 0.001f, 0.0f, 10.0f);
		trainChanged |= ImGui::ColorEdit4("車両の色", &train.color.x);
		if (trainChanged) {
			SetupTrainEmit();
		}

		follower_.SetConfig(train.follower);
		follower_.DrawImGui();
		train.follower = follower_.GetConfig();
	}

	ImGui::SeparatorText("地面");
	{
		Particle::FieldEmit::Desc& field = data_.fieldDesc;
		bool fieldChanged = false;
		fieldChanged |= ImGui::DragFloat3("範囲の中心", &field.center.x, 0.1f);
		fieldChanged |= ImGui::DragFloat2("範囲の半分の大きさ(XZ)", &field.halfSize.x, 0.1f, 0.0f, 10000.0f);
		fieldChanged |= ImGui::DragFloat("間隔", &field.spacing, 0.01f, 0.01f, 100.0f);
		fieldChanged |= ImGui::DragFloat("XZのばらつき", &field.jitter, 0.01f, 0.0f, 1.0f);
		fieldChanged |= ImGui::DragFloat("高さのばらつき", &field.heightJitter, 0.01f, 0.0f, 100.0f);
		fieldChanged |= ImGui::DragFloat("地面の粒のスケール", &field.particleScale, 0.001f, 0.0f, 10.0f);
		fieldChanged |= ImGui::ColorEdit4("地面の色", &field.color.x);
		if (fieldChanged) {
			SetupFieldEmit();
		}
		ImGui::Text("粒: %u x %u = %u / %u%s", fieldInfo_.countX, fieldInfo_.countZ, fieldInfo_.placedCount, fieldInfo_.capacity,
			fieldInfo_.truncated ? " (足りないので奥を削った)" : "");

		wave_->SetConfig(data_.wave);
		wave_->DrawImGui();
		data_.wave = wave_->GetConfig();
	}
#endif
}

bool StartScenery::SaveData() const {
	BinaryManager file;
	data_.Save(file);
	try {
		file.Write(Data::kFileName);
	} catch (const std::exception&) {
		return false;
	}
	return true;
}

bool StartScenery::LoadData() {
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

	// Initialize の後なら、読み込んだ値で並べ直す
	if (modelManager_) {
		SetupRailEmit();
		SetupTrainEmit();
		SetupFieldEmit();
	}
	return true;
}

void StartScenery::Data::Save(BinaryManager& manager) const {
	manager.Register(kVersion);

	manager.Register(railPosition);
	manager.Register(railDesc.particleScale);
	manager.Register(railDesc.maxAttempts);
	manager.Register(railDesc.seed);

	manager.Register(train.modelName);
	manager.Register(train.carCount);
	manager.Register(train.carSpacing);
	manager.Register(train.carScale);
	manager.Register(train.carHeight);
	manager.Register(train.particleScale);
	manager.Register(train.color);
	manager.Register(train.follower.maxSpeed);
	manager.Register(train.follower.acceleration);
	manager.Register(train.follower.deceleration);
	manager.Register(uint32_t(train.follower.endMode));

	manager.Register(fieldDesc.center);
	manager.Register(fieldDesc.halfSize);
	manager.Register(fieldDesc.spacing);
	manager.Register(fieldDesc.jitter);
	manager.Register(fieldDesc.heightJitter);
	manager.Register(fieldDesc.particleScale);
	manager.Register(fieldDesc.color);
	manager.Register(fieldDesc.seed);

	manager.Register(wave.amplitude);
	manager.Register(wave.length);
	manager.Register(wave.cycles);
	manager.Register(wave.revealWidth);
	manager.Register(wave.expandSpeed);
	manager.Register(wave.shrinkSpeed);
	manager.Register(wave.maxRadius);

	// v3
	manager.Register(train.flipForward);
}

bool StartScenery::Data::Load(BinaryManager& manager) {
	uint32_t version = 0;
	if (!ConfigFile::ReadVersion(manager, 1, kVersion, version)) {
		return false;
	}

	manager.Reverse(railPosition);
	manager.Reverse(railDesc.particleScale);
	manager.Reverse(railDesc.maxAttempts);
	manager.Reverse(railDesc.seed);

	manager.Reverse(train.modelName);
	manager.Reverse(train.carCount);
	manager.Reverse(train.carSpacing);
	manager.Reverse(train.carScale);
	manager.Reverse(train.carHeight);
	manager.Reverse(train.particleScale);
	manager.Reverse(train.color);
	manager.Reverse(train.follower.maxSpeed);
	manager.Reverse(train.follower.acceleration);
	manager.Reverse(train.follower.deceleration);
	uint32_t endMode = uint32_t(train.follower.endMode);
	manager.Reverse(endMode);
	train.follower.endMode = BezierFollower::EndMode(endMode);

	manager.Reverse(fieldDesc.center);
	manager.Reverse(fieldDesc.halfSize);
	manager.Reverse(fieldDesc.spacing);
	manager.Reverse(fieldDesc.jitter);
	manager.Reverse(fieldDesc.heightJitter);
	manager.Reverse(fieldDesc.particleScale);
	manager.Reverse(fieldDesc.color);
	manager.Reverse(fieldDesc.seed);

	if (version == 1) {
		// v1: speed, amplitude, length, damping の順。speed と damping は使わなくなったので読み飛ばす (cycles は既定値)
		float unused = 0.0f;
		manager.Reverse(unused);
		manager.Reverse(wave.amplitude);
		manager.Reverse(wave.length);
		manager.Reverse(unused);
	} else {
		manager.Reverse(wave.amplitude);
		manager.Reverse(wave.length);
		manager.Reverse(wave.cycles);
	}
	manager.Reverse(wave.revealWidth);
	manager.Reverse(wave.expandSpeed);
	manager.Reverse(wave.shrinkSpeed);
	manager.Reverse(wave.maxRadius);

	// v2 以前には flipForward が無いので既定値のまま
	if (version >= 3) {
		manager.Reverse(train.flipForward);
	}
	return true;
}

void StartScenery::Data::Validate() {
	const Data d{};
	auto sanitize3 = [](Vector3& v, const Vector3& fallback) {
		v.x = ConfigFile::Sanitize(v.x, -1.0e6f, 1.0e6f, fallback.x);
		v.y = ConfigFile::Sanitize(v.y, -1.0e6f, 1.0e6f, fallback.y);
		v.z = ConfigFile::Sanitize(v.z, -1.0e6f, 1.0e6f, fallback.z);
	};

	sanitize3(railPosition, d.railPosition);
	railDesc.particleScale = ConfigFile::Sanitize(railDesc.particleScale, 0.0f, 10.0f, d.railDesc.particleScale);
	railDesc.maxAttempts = ConfigFile::Sanitize(railDesc.maxAttempts, 1u, 256u);

	train.carCount = ConfigFile::Sanitize(train.carCount, 0u, kMaxCarCount);
	train.carSpacing = ConfigFile::Sanitize(train.carSpacing, 0.0f, 1000.0f, d.train.carSpacing);
	train.carScale = ConfigFile::Sanitize(train.carScale, 0.0f, 100.0f, d.train.carScale);
	train.carHeight = ConfigFile::Sanitize(train.carHeight, -100.0f, 100.0f, d.train.carHeight);
	train.particleScale = ConfigFile::Sanitize(train.particleScale, 0.0f, 10.0f, d.train.particleScale);
	train.color = ConfigFile::SanitizeColor(train.color, d.train.color);
	train.follower.maxSpeed = ConfigFile::Sanitize(train.follower.maxSpeed, 0.0f, 1000.0f, d.train.follower.maxSpeed);
	train.follower.acceleration = ConfigFile::Sanitize(train.follower.acceleration, 0.0f, 1000.0f, d.train.follower.acceleration);
	train.follower.deceleration = ConfigFile::Sanitize(train.follower.deceleration, 0.0f, 1000.0f, d.train.follower.deceleration);
	if (uint32_t(train.follower.endMode) > uint32_t(BezierFollower::EndMode::PingPong)) {
		train.follower.endMode = d.train.follower.endMode;
	}

	sanitize3(fieldDesc.center, d.fieldDesc.center);
	fieldDesc.halfSize = ConfigFile::Sanitize(fieldDesc.halfSize, d.fieldDesc.halfSize);
	fieldDesc.halfSize.x = std::clamp(fieldDesc.halfSize.x, 0.0f, 10000.0f);
	fieldDesc.halfSize.y = std::clamp(fieldDesc.halfSize.y, 0.0f, 10000.0f);
	fieldDesc.spacing = ConfigFile::Sanitize(fieldDesc.spacing, 0.01f, 100.0f, d.fieldDesc.spacing);
	fieldDesc.jitter = ConfigFile::Sanitize(fieldDesc.jitter, 0.0f, 1.0f, d.fieldDesc.jitter);
	fieldDesc.heightJitter = ConfigFile::Sanitize(fieldDesc.heightJitter, 0.0f, 100.0f, d.fieldDesc.heightJitter);
	fieldDesc.particleScale = ConfigFile::Sanitize(fieldDesc.particleScale, 0.0f, 10.0f, d.fieldDesc.particleScale);
	fieldDesc.color = ConfigFile::SanitizeColor(fieldDesc.color, d.fieldDesc.color);

	wave.amplitude = ConfigFile::Sanitize(wave.amplitude, -50.0f, 50.0f, d.wave.amplitude);
	wave.length = ConfigFile::Sanitize(wave.length, 0.01f, 100.0f, d.wave.length);
	wave.cycles = ConfigFile::Sanitize(wave.cycles, 0.0f, 10.0f, d.wave.cycles);
	wave.revealWidth = ConfigFile::Sanitize(wave.revealWidth, 0.0f, 100.0f, d.wave.revealWidth);
	wave.expandSpeed = ConfigFile::Sanitize(wave.expandSpeed, 0.0f, 1000.0f, d.wave.expandSpeed);
	wave.shrinkSpeed = ConfigFile::Sanitize(wave.shrinkSpeed, 0.0f, 1000.0f, d.wave.shrinkSpeed);
	wave.maxRadius = ConfigFile::Sanitize(wave.maxRadius, 0.0f, 10000.0f, d.wave.maxRadius);
}
