#include "AreaMessage.h"

AreaMessage::AreaMessage(SHEngine::TextureData* textureData, ParticleSystem* planeParticle, ICC* icc,
	AreaTriggerSystem* areaTriggerSystem, const std::string& triggerName) :
	triggerName_(triggerName) {
	image_ = std::make_unique<Particle::Image>(planeParticle, textureData, icc);
	areaTriggerSystem_ = areaTriggerSystem;
	visibility_ = 0.0f;
}

void AreaMessage::Update(float deltaTime) {
	if (areaTriggerSystem_->IsInside(triggerName_)) {
		visibility_ += deltaTime;
	} else {
		visibility_ -= deltaTime;
	}

	image_->SetVisibility(visibility_);
}

void AreaMessage::DrawImGui() {
	image_->DrawImGui();
}
