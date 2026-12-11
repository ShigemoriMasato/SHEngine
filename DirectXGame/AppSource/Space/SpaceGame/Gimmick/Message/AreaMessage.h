#pragma once
#include <UI/ParticleImage.h>

class AreaMessage {
public:

	AreaMessage(SHEngine::TextureData* textureData, ParticleSystem* planeParticle, ICC* icc);
	~AreaMessage();

	void Initialize();

private:

	Particle::Emitter* emitter_;
	SHEngine::ComputeTrigger* initialize_;

};
