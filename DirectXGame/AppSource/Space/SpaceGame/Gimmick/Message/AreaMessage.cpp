#include "AreaMessage.h"
#include <Tool/Binary/BinaryManager.h>
#include <Tool/Binary/ConfigFile.h>
#include <Utility/MatrixFactory.h>
#include <algorithm>
#include <imgui/imgui.h>

namespace {
	constexpr float kMinFadeTime = 0.05f;
	constexpr float kMaxFadeTime = 10.0f;
	constexpr float kMaxPosition = 100000.0f;
}

AreaMessage::AreaMessage(SHEngine::TextureData* textureData, ParticleSystem* planeParticle, ICC* icc,
	AreaTriggerSystem* areaTriggerSystem, const std::string& triggerName)
	: image_(std::make_unique<Particle::Image>(planeParticle, textureData, icc))
	, currentTexture_(textureData)
	, targetTexture_(textureData)
	, areaTriggerSystem_(areaTriggerSystem)
	, triggerName_(triggerName) {
}

void AreaMessage::SetTexture(SHEngine::TextureData* textureData) {
	targetTexture_ = textureData;
}

void AreaMessage::SetConfig(const Config& config) {
	const Config defaults{};
	config_ = config;
	config_.position.x = ConfigFile::Sanitize(config_.position.x, -kMaxPosition, kMaxPosition, defaults.position.x);
	config_.position.y = ConfigFile::Sanitize(config_.position.y, -kMaxPosition, kMaxPosition, defaults.position.y);
	config_.position.z = ConfigFile::Sanitize(config_.position.z, -kMaxPosition, kMaxPosition, defaults.position.z);
	config_.fadeTime = ConfigFile::Sanitize(config_.fadeTime, kMinFadeTime, kMaxFadeTime, defaults.fadeTime);
	config_.image.Validate();
	image_->SetConfig(config_.image);
}

void AreaMessage::Update(float deltaTime) {
	// 画像を変えるときは、エリアの中でも先に霧散させる
	const bool isSwitching = currentTexture_ != targetTexture_;
	const bool isVisible = areaTriggerSystem_->IsInside(triggerName_) && !isSwitching;
	const float step = deltaTime / config_.fadeTime;
	visibility_ = std::clamp(visibility_ + (isVisible ? step : -step), 0.0f, 1.0f);

	// 見えなくなってから差し替える。次のフレームから、エリアの中なら新しい画像で集まる
	if (isSwitching && visibility_ <= 0.0f) {
		image_->ChengeTexture(targetTexture_);
		currentTexture_ = targetTexture_;
	}

	image_->SetVisibility(visibility_);
	image_->SetTransform(Matrix::MakeTranslationMatrix(config_.position));
}

void AreaMessage::DrawImGui() {
#ifdef USE_IMGUI
	Config config = config_;
	bool changed = ImGui::DragFloat3("位置", &config.position.x, 0.1f);
	changed |= ImGui::DragFloat("集まる・霧散する時間[秒]", &config.fadeTime, 0.01f, kMinFadeTime, kMaxFadeTime);
	changed |= config.image.DrawImGui();
	if (changed) {
		SetConfig(config);
	}
	ImGui::Text("エリア \"%s\" : %s", triggerName_.c_str(), areaTriggerSystem_->IsInside(triggerName_) ? "中" : "外");
#endif
}

void AreaMessage::SaveData(BinaryManager& file) const {
	file.Register(config_.position);
	file.Register(config_.fadeTime);
	config_.image.Save(file);
}

bool AreaMessage::LoadData(BinaryManager& file) {
	Config loaded{};
	file.Reverse(loaded.position);
	file.Reverse(loaded.fadeTime);
	loaded.image.Load(file);
	if (file.IsFailed()) {
		return false;
	}
	SetConfig(loaded);
	return true;
}
