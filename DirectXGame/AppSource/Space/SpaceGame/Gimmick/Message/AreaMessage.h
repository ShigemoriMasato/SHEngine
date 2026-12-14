#pragma once
#include <UI/ParticleImage.h>
#include <AreaTrigger/AreaTriggerSystem.h>

/// @brief エリアに入ったときにパーティクルで画像を表示する
class AreaMessage {
public:

	AreaMessage(SHEngine::TextureData* textureData, ParticleSystem* planeParticle, ICC* icc,
		AreaTriggerSystem* areaTriggerSystem, const std::string& triggerName);

	void Update(float deltaTime);

	void DrawImGui();

private:

	std::unique_ptr<Particle::Image> image_;
	float visibility_ = 0.0f;
	SHEngine::ComputeTrigger* initialize_;

	AreaTriggerSystem* areaTriggerSystem_;
	const std::string triggerName_;

};
