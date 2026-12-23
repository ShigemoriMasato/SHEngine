#include "TutorialMessage.h"
#include <Assets/Texture/TextureManager.h>
#include <Space/SpaceGame/Common/AreaTriggerNames.h>

namespace {
	constexpr const char* kKeyboardTexture = "Texture/UI/InputPrompts/KeyBoard/MoveInfo.png";
	constexpr const char* kControllerTexture = "Texture/UI/InputPrompts/XBox/MoveInfo.png";

	// 既定の置き場所(開始位置の左手前)。明るい壁に重なると読めないので、壁より下に置く。保存した調整値があればそちらを使う
	AreaMessage::Config MakeDefaultConfig() {
		AreaMessage::Config config;
		config.position = { -14.0f, -3.0f, -45.0f };
		config.image.pixelSize = 0.05f;
		return config;
	}
}

TutorialMessage::TutorialMessage(SHEngine::TextureManager* textureManager, ParticleSystem* planeParticle, ICC* icc,
	AreaTriggerSystem* areaTriggerSystem)
	: keyboardTexture_(textureManager->GetTextureData(kKeyboardTexture))
	, controllerTexture_(textureManager->GetTextureData(kControllerTexture))
	, message_(keyboardTexture_, planeParticle, icc, areaTriggerSystem, AreaTriggerName::kTutorial) {
	message_.SetConfig(MakeDefaultConfig());
}

void TutorialMessage::Update(float deltaTime, InputDevice device) {
	message_.SetTexture(device == InputDevice::Controller ? controllerTexture_ : keyboardTexture_);
	message_.Update(deltaTime);
}

void TutorialMessage::DrawImGui() {
	message_.DrawImGui();
}
