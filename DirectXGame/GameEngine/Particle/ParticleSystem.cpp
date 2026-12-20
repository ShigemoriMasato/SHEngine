#include "ParticleSystem.h"
#include <Tool/GpuProfiler/GpuProfileScope.h>

ParticleSystem::ParticleSystem(uint32_t particleCount, bool isCube, SHEngine::BufferContainer* parent) {
	if (!parent) {
		throw std::invalid_argument("ParticleSystem requires a parent BufferContainer");
	}
	container_ = parent->CreateChild("Pool");

	data_.Initialize(container_, particleCount);
	freeList_.Initialize(container_, particleCount);

	processor_ = std::make_unique<Particle::Processor>(&data_, &freeList_);

	renderer_ = std::make_unique<Particle::Renderer>();
	renderer_->Initialize(&data_, container_, isCube);
	renderer_->SetInstance(particleCount);
}

void ParticleSystem::Initialize(ICC* icc) {
	processor_->Initialize(icc);
}

void ParticleSystem::Update(ICC* icc) {
	renderer_->Update();
	processor_->Update();

	std::erase_if(emitters_, [&](const std::unique_ptr<Particle::Emitter>& emitter) {
		if (!emitter->IsReleased()) {
			return false;
		}
		ReleaseEmitter(emitter.get(), icc);
		return true;
	});

	for (auto& emitter : emitters_) {
		emitter->Update(processor_->GetKey(), icc);
	}
}

void ParticleSystem::Draw(DCC* dcc) {
	GpuTimeScope drawTime(dcc, drawProfilePath_);
	renderer_->Draw(dcc);
}

Particle::Emitter* ParticleSystem::CreateEmitter(int countNum, ICC* icc, const std::string& name) {
	const uint32_t id = GetNextEmitterID();
	const std::string emitterName = name.empty() ? "Emitter" + std::to_string(id) : name;
	auto emitter = std::make_unique<Particle::Emitter>(id, countNum, &data_, &freeList_, processor_.get(), icc, container_, emitterName);
	emitters_.push_back(std::move(emitter));
	return emitters_.back().get();
}

void ParticleSystem::SetCamera(const Camera* camera) {
	renderer_->SetCamera(camera);
}

uint32_t ParticleSystem::GetNextEmitterID() {
	uint32_t id;
	if (releasedEmitterIDs_.empty()) {
		id = nextEmitterID_++;

		if (id >= data_.parentMatricesMaxNum) {
			assert(false && "ParticleSystem: too many emitters. Increase parentMatricesMaxNum");
			// 親行列がない状態で作成する
			return 0xffffffff;
		}

		return id;
	}
	id = releasedEmitterIDs_.top();
	releasedEmitterIDs_.pop();
	return id;
}

void ParticleSystem::ReleaseEmitter(Particle::Emitter* emitter, ICC* icc) {
	processor_->Release(emitter->GetIndexList(), emitter->GetCountBuffer(), emitter->GetParticleCount(), icc);
	container_->ReleaseChild(emitter->GetBufferContainer()->GetName());
	if (emitter->GetID() != 0xffffffff) {
		releasedEmitterIDs_.push(emitter->GetID());
		processor_->SetParentMatrix(emitter->GetID(), Matrix4x4::Identity());
	}
}
