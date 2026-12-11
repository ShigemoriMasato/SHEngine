#include "AreaMessage.h"

AreaMessage::AreaMessage(SHEngine::TextureData* textureData, ParticleSystem* planeParticle, ICC* icc) {
	auto textureSize = textureData->GetSize();
	uint32_t emitCount = textureSize.first * textureSize.second;
	emitter_ = planeParticle->CreateEmitter(emitCount, icc, "AreaMessage");
}

AreaMessage::~AreaMessage() {
	emitter_->Release();
}

void AreaMessage::Initialize() {
}
