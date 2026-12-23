#include "Whale.h"
#include <Assets/Model/ModelManager.h>
#include <Tool/Binary/BinaryManager.h>
#include <Tool/Binary/ConfigFile.h>
#include <Tool/GpuProfiler/GpuProfileScope.h>
#include <Utility/MatrixFactory.h>
#include <Utility/Operator.h>
#include <algorithm>
#include <imgui/imgui.h>

namespace {

	// 深い所を透明にし始めるときに、急に消えないようにかける時間 [s]
	constexpr float kDiveBlendTime = 1.0f;
	// 続けて水面に落ちたとき、1回にまとめる時間 [s]
	constexpr float kLandingInterval = 1.0f;
	// 調整用の表示で、カプセル1つに並べる球の数
	constexpr uint32_t kSpheresPerCapsule = 12;

}

Whale::Whale(SHEngine::BufferContainer* container) : container_(container) {
	drawConfigBuffer_ = container_->Create(BufferType::CBV, sizeof(DrawConfig), 1, BufferNum::MatchSwapChain, "DrawConfig");
	LoadData();
}

void Whale::Initialize(SHEngine::ModelManager* modelManager) {
	const ModelData* model = modelManager->GetModelData(kModelName);
	animator_.Initialize(model, modelManager->LoadAnimation(kModelName));
	capsules_ = FitBoneCapsules(*model, kMaxCapsules);

	// 再初期化で呼ばれても、GPUのバッファは作り直さない
	if (!renderer_) {
		renderer_ = std::make_unique<SkinnedModelRenderer>(container_, model);
		renderer_->SetPS("Game/Whale.PS.hlsl");
		renderer_->SetPSBuffer(BufferType::CBV, 1, drawConfigBuffer_);

		capsuleRenderer_ = std::make_unique<InstancedModelRenderer>(
			modelManager->GetModelData(SHEngine::TestModel::Sphere), kMaxCapsules * kSpheresPerCapsule);
		capsuleRenderer_->Initialize();
	}

	isPlaying_ = false;
	isPaused_ = false;
	time_ = 0.0f;
}

void Whale::Start(OceanSystem& ocean) {
	// 始まりの位置へ飛ぶので、速度を引き継がない
	RemoveBodies(ocean);
	previousHeights_.clear();
	landingCooldown_ = 0.0f;
	time_ = 0.0f;
	isPlaying_ = true;
	isPaused_ = false;
}

void Whale::Stop(OceanSystem& ocean) {
	isPlaying_ = false;
	isPaused_ = false;
	RemoveBodies(ocean);
}

void Whale::Seek(float time) {
	if (!isPlaying_) {
		return;
	}
	time_ = std::clamp(time, 0.0f, animator_.GetDuration());
	isPaused_ = true;
}

Whale::Event Whale::Update(float deltaTime, OceanSystem& ocean) {
	if (!isPlaying_) {
		return Event::None;
	}

	if (!isPaused_) {
		time_ += deltaTime * data_.speed;
	}
	if (time_ >= animator_.GetDuration()) {
		Stop(ocean);
		return Event::None;
	}

	const Matrix4x4 world = Matrix::MakeAffineMatrix(
		{ data_.scale, data_.scale, data_.scale }, { 0.0f, data_.yaw, 0.0f }, data_.offset) * parentMatrix_;
	animator_.SetTime(time_);
	renderer_->SetPose(animator_.GetPalette());
	renderer_->SetWorldMatrix(world);

	DrawConfig config;
	config.waterLevel = ocean.GetConfig().center.y;
	config.fadeDepth = data_.fadeDepth;
	config.fadeRange = data_.fadeRange;
	config.depthFade = std::clamp((time_ - data_.diveTime) / kDiveBlendTime, 0.0f, 1.0f);
	config.opacity = data_.fadeInTime > 0.0f ? std::clamp(time_ / data_.fadeInTime, 0.0f, 1.0f) : 1.0f;
	config.brightness = data_.brightness;
	drawConfigBuffer_->CopyBuffer(&config, sizeof(DrawConfig));

	UpdateBodies(world, ocean);
	UpdateCapsuleRenderer();
	return CheckWaterCrossing(deltaTime, config.waterLevel);
}

float Whale::GetBoneRadiusScale(const std::string& bone) const {
	const auto it = data_.boneRadiusScales.find(bone);
	return it != data_.boneRadiusScales.end() ? it->second : 1.0f;
}

void Whale::RemoveBodies(OceanSystem& ocean) {
	for (uint32_t i = 0; i < kMaxCapsules; ++i) {
		ocean.RemoveBody(kFirstBodyIndex + i);
	}
}

void Whale::UpdateBodies(const Matrix4x4& world, OceanSystem& ocean) {
	bodies_.resize(capsules_.size());
	for (uint32_t i = 0; i < uint32_t(capsules_.size()); ++i) {
		const BoneCapsule& capsule = capsules_[i];
		const Matrix4x4 matrix = animator_.GetNodeMatrix(capsule.node) * world;
		// アーマチュアにスケールが付いていても合うように、行列から大きさを取り出す
		const float matrixScale = Vector3(matrix.m[0][0], matrix.m[0][1], matrix.m[0][2]).Length();

		OceanSystem::Body& body = bodies_[i];
		body.start = capsule.start * matrix;
		body.end = capsule.end * matrix;
		body.radius = capsule.radius * matrixScale * data_.radiusScale * GetBoneRadiusScale(capsule.name);

		if (body.radius > 0.0f) {
			ocean.SetBody(kFirstBodyIndex + i, body);
		} else {
			ocean.RemoveBody(kFirstBodyIndex + i);
		}
	}
}

Whale::Event Whale::CheckWaterCrossing(float deltaTime, float waterLevel) {
	landingCooldown_ = std::max(landingCooldown_ - deltaTime, 0.0f);

	const bool hasPrevious = previousHeights_.size() == bodies_.size();
	previousHeights_.resize(bodies_.size());

	Event event = Event::None;
	for (size_t i = 0; i < bodies_.size(); ++i) {
		const float height = (bodies_[i].start.y + bodies_[i].end.y) * 0.5f - waterLevel;
		const float previous = previousHeights_[i];
		previousHeights_[i] = height;
		if (!hasPrevious || deltaTime <= 0.0f) {
			continue;
		}

		if (i == 0 && previous < 0.0f && height >= 0.0f) {
			// 一番大きいカプセル = 胴体
			event = Event::Breach;
		} else if (previous >= 0.0f && height < 0.0f && landingCooldown_ <= 0.0f
			&& (previous - height) / deltaTime > data_.landingSpeed) {
			event = Event::Landing;
			landingCooldown_ = kLandingInterval;
		}
	}
	return event;
}

void Whale::UpdateCapsuleRenderer() {
	capsuleInstances_.clear();
	if (showCapsules_) {
		for (const OceanSystem::Body& body : bodies_) {
			for (uint32_t i = 0; i < kSpheresPerCapsule; ++i) {
				const float t = float(i) / float(kSpheresPerCapsule - 1);
				ModelInstance& instance = capsuleInstances_.emplace_back();
				instance.world = Matrix::MakeScaleTranslationMatrix(
					body.radius / capsuleRenderer_->GetModelRadius(), body.start + (body.end - body.start) * t);
				instance.color = { 0.9f, 0.5f, 0.2f, 1.0f };
			}
		}
	}
	capsuleRenderer_->SetInstances(capsuleInstances_);
}

void Whale::Draw(DCC* dcc, const Camera* camera) {
	if (!isPlaying_) {
		return;
	}
	GpuTimeScope profile(dcc, "Whale/[描画]");
	if (showCapsules_) {
		capsuleRenderer_->Draw(dcc, camera);
	} else {
		renderer_->Draw(dcc, camera);
	}
}

// ============================================================
// ImGui
// ============================================================

void Whale::DrawImGui() {
#ifdef USE_IMGUI
	if (ImGui::Button("保存")) {
		SaveData();
	}
	ImGui::SameLine();
	if (ImGui::Button("読み込み")) {
		LoadData();
	}
	ImGui::SameLine();
	if (ImGui::Button("既定値に戻す")) {
		data_ = Data{};
	}

	ImGui::BeginDisabled(!isPlaying_);
	ImGui::Checkbox("一時停止", &isPaused_);
	if (ImGui::SliderFloat("時刻", &time_, 0.0f, animator_.GetDuration(), "%.2f 秒")) {
		isPaused_ = true;
	}
	ImGui::EndDisabled();
	ImGui::SetItemTooltip("再生中だけ動かせる。動かすと一時停止する");

	ImGui::SeparatorText("配置");
	ImGui::DragFloat3("位置", &data_.offset.x, 0.1f);
	ImGui::SetItemTooltip("海の中心から。Y = 0 で、モデルの高さ 0 が水面に合う");
	ImGui::SliderAngle("向き", &data_.yaw, -180.0f, 180.0f);
	ImGui::DragFloat("スケール", &data_.scale, 0.01f, 0.01f, 100.0f, "%.2f", ImGuiSliderFlags_AlwaysClamp);
	ImGui::DragFloat("再生の速さ", &data_.speed, 0.01f, 0.05f, 5.0f, "%.2f", ImGuiSliderFlags_AlwaysClamp);

	ImGui::SeparatorText("見た目");
	ImGui::DragFloat("明るさ", &data_.brightness, 0.01f, 0.0f, 10.0f, "%.2f", ImGuiSliderFlags_AlwaysClamp);
	ImGui::DragFloat("現れる時間", &data_.fadeInTime, 0.01f, 0.0f, 10.0f, "%.2f", ImGuiSliderFlags_AlwaysClamp);
	ImGui::DragFloat("潜り始める時刻", &data_.diveTime, 0.05f, 0.0f, 600.0f, "%.2f", ImGuiSliderFlags_AlwaysClamp);
	ImGui::SetItemTooltip("アニメーションのこの時刻より後だけ、深い所が透明になる");
	ImGui::DragFloat("透け始める深さ", &data_.fadeDepth, 0.05f, 0.0f, 200.0f, "%.2f", ImGuiSliderFlags_AlwaysClamp);
	ImGui::DragFloat("消えるまでの深さ", &data_.fadeRange, 0.05f, 0.1f, 200.0f, "%.2f", ImGuiSliderFlags_AlwaysClamp);

	ImGui::SeparatorText("水を動かすカプセル");
	ImGui::Checkbox("クジラの代わりにカプセルを描く", &showCapsules_);
	ImGui::DragFloat("全体の太さ", &data_.radiusScale, 0.01f, 0.0f, 10.0f, "%.2f", ImGuiSliderFlags_AlwaysClamp);
	for (const BoneCapsule& capsule : capsules_) {
		float scale = GetBoneRadiusScale(capsule.name);
		if (ImGui::DragFloat(capsule.name.c_str(), &scale, 0.01f, 0.0f, 10.0f, "%.2f", ImGuiSliderFlags_AlwaysClamp)) {
			data_.boneRadiusScales[capsule.name] = scale;
		}
		ImGui::SetItemTooltip("このボーンの太さの倍率。0 で水を動かさなくなる");
	}

	ImGui::SeparatorText("カメラの揺れ");
	ImGui::DragFloat("揺れる着水の速さ", &data_.landingSpeed, 0.1f, 0.0f, 200.0f, "%.1f", ImGuiSliderFlags_AlwaysClamp);
#endif
}

// ============================================================
// 保存
// ============================================================

bool Whale::SaveData() const {
	return ConfigFile::Save(Data::kFileName, data_);
}

bool Whale::LoadData() {
	return ConfigFile::Load(Data::kFileName, data_);
}

void Whale::Data::Save(BinaryManager& manager) const {
	manager.Register(kVersion);

	manager.Register(offset);
	manager.Register(yaw);
	manager.Register(scale);
	manager.Register(speed);
	manager.Register(fadeInTime);
	manager.Register(diveTime);
	manager.Register(fadeDepth);
	manager.Register(fadeRange);
	manager.Register(brightness);
	manager.Register(landingSpeed);

	manager.Register(radiusScale);
	manager.Register(uint32_t(boneRadiusScales.size()));
	for (const auto& [name, value] : boneRadiusScales) {
		manager.Register(name);
		manager.Register(value);
	}
}

bool Whale::Data::Load(BinaryManager& manager) {
	if (!ConfigFile::ReadVersion(manager, kVersion)) {
		return false;
	}

	manager.Reverse(offset);
	manager.Reverse(yaw);
	manager.Reverse(scale);
	manager.Reverse(speed);
	manager.Reverse(fadeInTime);
	manager.Reverse(diveTime);
	manager.Reverse(fadeDepth);
	manager.Reverse(fadeRange);
	manager.Reverse(brightness);
	manager.Reverse(landingSpeed);

	manager.Reverse(radiusScale);
	uint32_t count = 0;
	manager.Reverse(count);
	for (uint32_t i = 0; i < count && !manager.IsFailed(); ++i) {
		std::string name;
		float value = 1.0f;
		manager.Reverse(name);
		manager.Reverse(value);
		boneRadiusScales[name] = value;
	}
	return !manager.IsFailed();
}

void Whale::Data::Validate() {
	const Data d{};
	offset.x = ConfigFile::Sanitize(offset.x, -1.0e6f, 1.0e6f, d.offset.x);
	offset.y = ConfigFile::Sanitize(offset.y, -1.0e6f, 1.0e6f, d.offset.y);
	offset.z = ConfigFile::Sanitize(offset.z, -1.0e6f, 1.0e6f, d.offset.z);
	yaw = ConfigFile::Sanitize(yaw, -100.0f, 100.0f, d.yaw);
	scale = ConfigFile::Sanitize(scale, 0.01f, 100.0f, d.scale);
	speed = ConfigFile::Sanitize(speed, 0.05f, 5.0f, d.speed);
	fadeInTime = ConfigFile::Sanitize(fadeInTime, 0.0f, 10.0f, d.fadeInTime);
	diveTime = ConfigFile::Sanitize(diveTime, 0.0f, 600.0f, d.diveTime);
	fadeDepth = ConfigFile::Sanitize(fadeDepth, 0.0f, 200.0f, d.fadeDepth);
	fadeRange = ConfigFile::Sanitize(fadeRange, 0.1f, 200.0f, d.fadeRange);
	brightness = ConfigFile::Sanitize(brightness, 0.0f, 10.0f, d.brightness);
	landingSpeed = ConfigFile::Sanitize(landingSpeed, 0.0f, 200.0f, d.landingSpeed);
	radiusScale = ConfigFile::Sanitize(radiusScale, 0.0f, 10.0f, d.radiusScale);
	for (auto& [name, value] : boneRadiusScales) {
		value = ConfigFile::Sanitize(value, 0.0f, 10.0f, 1.0f);
	}
}
