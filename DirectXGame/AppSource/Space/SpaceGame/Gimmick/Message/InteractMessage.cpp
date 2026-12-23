#include "InteractMessage.h"
#include <Assets/Texture/TextureManager.h>
#include <Tool/Binary/BinaryManager.h>
#include <Tool/Binary/ConfigFile.h>
#include <Utility/MatrixFactory.h>
#include <algorithm>
#include <numbers>
#include <imgui/imgui.h>

namespace {
	constexpr const char* kKeyboardTexture = "Texture/UI/InputPrompts/KeyBoard/InteractInfo.png";
	constexpr const char* kControllerTexture = "Texture/UI/InputPrompts/XBox/InteractInfo.png";

	constexpr float kMaxWaitTime = 60.0f;
	constexpr float kMinFadeTime = 0.05f;
	constexpr float kMaxFadeTime = 10.0f;
	constexpr float kMaxHeight = 100.0f;
}

InteractMessage::Config::Config() {
	image.pixelSize = 0.08f;
	// 白だと、明るい壁や光のにじみで文字が埋もれて読めない
	image.tint = { 0.9f, 0.45f, 0.05f, 1.0f };
	// 画像を床に寝かせるので、ローカルの -Z がワールドの上になる
	image.drift = { 0.0f, 0.0f, -0.5f };
}

void InteractMessage::Config::Validate() {
	const Config defaults{};
	waitTime = ConfigFile::Sanitize(waitTime, 0.0f, kMaxWaitTime, defaults.waitTime);
	fadeTime = ConfigFile::Sanitize(fadeTime, kMinFadeTime, kMaxFadeTime, defaults.fadeTime);
	height = ConfigFile::Sanitize(height, 0.0f, kMaxHeight, defaults.height);
	image.Validate();
}

InteractMessage::InteractMessage(SHEngine::TextureManager* textureManager, ParticleSystem* planeParticle, ICC* icc,
	const InteractAreaHandle* area)
	: area_(area)
	, keyboardTexture_(textureManager->GetTextureData(kKeyboardTexture))
	, controllerTexture_(textureManager->GetTextureData(kControllerTexture))
	, currentTexture_(keyboardTexture_)
	, image_(std::make_unique<Particle::Image>(planeParticle, keyboardTexture_, icc)) {
	SetConfig(config_);
}

void InteractMessage::SetConfig(const Config& config) {
	config_ = config;
	config_.Validate();
	image_->SetConfig(config_.image);
}

void InteractMessage::Update(float deltaTime, InputDevice device, float cameraYaw) {
	// 枯れている間に押すと最初の状態に戻ってしまうので、案内しない
	const bool isActive = area_->GetState() == InteractAreaSystem::State::Active;
	if (isActive && area_->IsInside() && !area_->IsInteracted()) {
		idleTime_ = std::min(idleTime_ + deltaTime, kMaxWaitTime);
	} else {
		idleTime_ = 0.0f;
	}

	// 見えない間に、画像と向きを合わせておく
	SHEngine::TextureData* texture = device == InputDevice::Controller ? controllerTexture_ : keyboardTexture_;
	if (visibility_ <= 0.0f) {
		if (currentTexture_ != texture) {
			image_->ChengeTexture(texture);
			currentTexture_ = texture;
		}
		yaw_ = cameraYaw;
	}

	// 表示中にデバイスが変わったら、いったん霧散させてから新しい画像で集め直す
	const bool isVisible = idleTime_ > 0.0f && idleTime_ >= config_.waitTime && currentTexture_ == texture;
	const float step = deltaTime / config_.fadeTime;
	visibility_ = std::clamp(visibility_ + (isVisible ? step : -step), 0.0f, 1.0f);

	image_->SetVisibility(visibility_);
	image_->SetTransform(
		Matrix::MakeRotationXMatrix(std::numbers::pi_v<float> * 0.5f) *
		Matrix::MakeRotationYMatrix(yaw_) *
		Matrix::MakeTranslationMatrix({ 0.0f, config_.height, 0.0f }) *
		area_->GetMatrix());
}

void InteractMessage::DrawImGui() {
#ifdef USE_IMGUI
	Config config = config_;
	bool changed = ImGui::DragFloat("表示するまでの時間[秒]", &config.waitTime, 0.05f, 0.0f, kMaxWaitTime);
	changed |= ImGui::DragFloat("集まる・霧散する時間[秒]", &config.fadeTime, 0.01f, kMinFadeTime, kMaxFadeTime);
	changed |= ImGui::DragFloat("床からの高さ", &config.height, 0.01f, 0.0f, kMaxHeight);
	changed |= config.image.DrawImGui();
	if (changed) {
		SetConfig(config);
	}
	ImGui::Text("エリア : %s / 経過 : %.1f 秒", area_->IsInside() ? "中" : "外", idleTime_);
#endif
}

void InteractMessage::SaveData(BinaryManager& file) const {
	file.Register(config_.waitTime);
	file.Register(config_.fadeTime);
	file.Register(config_.height);
	config_.image.Save(file);
}

bool InteractMessage::LoadData(BinaryManager& file) {
	Config loaded{};
	file.Reverse(loaded.waitTime);
	file.Reverse(loaded.fadeTime);
	file.Reverse(loaded.height);
	loaded.image.Load(file);
	if (file.IsFailed()) {
		return false;
	}
	SetConfig(loaded);
	return true;
}
