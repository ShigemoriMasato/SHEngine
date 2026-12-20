#include "Emitter.h"
#include <Tool/GpuProfiler/GpuProfileScope.h>

Particle::Emitter::Emitter(uint32_t emitterID, uint32_t particleCount, Data* data, FreeList* freeList, Processor* processor, ICC* icc, SHEngine::BufferContainer* container, const std::string& name) :
	processorKey_(processor->GetKey()),
	countNum_(particleCount),
	id_(emitterID),
	processor_(processor),
	name_(name),
	profilePath_(GpuProfileScope::MakePath(name + "#" + std::to_string(emitterID))) {
	data_ = data;
	// Resourceウィンドウでは "ParticleSystem/<エミッター名>#<ID>" に出る
	// CreateChildは同名の子を共有するため、同名のエミッターが同時に存在してもバッファが混ざらないようIDを付けて一意にする
	bufferContainer_ = container->CreateChild(name_ + "#" + std::to_string(id_));
	SHEngine::BufferContainer* own = bufferContainer_;
	indexList_ = own->Create(BufferType::SRV_UAV, sizeof(uint32_t), countNum_, BufferNum::Single, "IndexList");
	emitterID_ = own->Create(BufferType::CBV, sizeof(uint32_t), 1, BufferNum::MatchSwapChain, "EmitterID");
	emitterID_->CopyBuffer(&emitterID, sizeof(emitterID));
	countBuffer_ = own->Create(BufferType::CBV, sizeof(uint32_t), 1, BufferNum::MatchSwapChain, "ParticleCount");
	countBuffer_->CopyBuffer(&countNum_, sizeof(countNum_));

	processor->Allocate(indexList_, emitterID_, countBuffer_, countNum_, icc);
}

void Particle::Emitter::Update(uint32_t processorKey, ICC* icc) {
	if (processorKey != processorKey_) {
		return;
	}

	if (requests_.empty() && !updateTrigger_) {
		return;
	}

	GpuTimeScope emitterTime(icc, profilePath_);
	// グラフ名 "Particle/<エミッター名>/<Trigger名>" のうち、Trigger名だけを計測名にする
	const size_t triggerNamePos = std::string("Particle/").size() + name_.size() + 1;

	// Requestされたグラフ(1回だけ)。Request時点の引数で実行する
	for (auto& request : requests_) {
		GpuTimeScope triggerTime(icc, request.trigger->GetName().substr(triggerNamePos));
		request.trigger->Fire(icc, request.arguments);
	}
	requests_.clear();

	if (updateTrigger_) {
		GpuTimeScope triggerTime(icc, updateTrigger_->GetName().substr(triggerNamePos));
		updateTrigger_->Fire(icc);
	}
}

SHEngine::ComputeTrigger* Particle::Emitter::CreateTrigger(const std::string& triggerName) {
	auto it = triggers_.find(triggerName);
	if (it != triggers_.end()) {
		return it->second.get();
	}

	auto trigger = std::make_unique<SHEngine::ComputeTrigger>("Particle/" + name_ + "/" + triggerName);

	// パーティクル共通のバッファを、何もつながっていないピンの既定にする
	trigger->BindDefault(BufferType::CBV, 0, countBuffer_, "ParticleCount");
	trigger->BindDefault(BufferType::SRV, 0, indexList_, "IndexList");
	trigger->BindDefault(BufferType::UAV, 0, data_->positions, "Positions");
	trigger->BindDefault(BufferType::UAV, 1, data_->rotations, "Rotations");
	trigger->BindDefault(BufferType::UAV, 2, data_->scales, "Scales");
	trigger->BindDefault(BufferType::UAV, 3, data_->colors, "Colors");

	// 別のレジスタで使いたい場合用に、引数としても渡しておく
	trigger->Bind("ParticleCount", countBuffer_);
	trigger->Bind("IndexList", indexList_);
	trigger->Bind("Positions", data_->positions);
	trigger->Bind("Rotations", data_->rotations);
	trigger->Bind("Scales", data_->scales);
	trigger->Bind("Colors", data_->colors);
	trigger->SetCount("Particles", countNum_);

	SHEngine::ComputeTrigger* result = trigger.get();
	triggers_[triggerName] = std::move(trigger);
	return result;
}

SHEngine::ComputeTrigger* Particle::Emitter::GetTrigger(const std::string& triggerName) const {
	auto it = triggers_.find(triggerName);
	return it != triggers_.end() ? it->second.get() : nullptr;
}

SHEngine::ComputeTrigger* Particle::Emitter::SetUpdateGraph(const std::string& triggerName) {
	updateTrigger_ = CreateTrigger(triggerName);
	return updateTrigger_;
}

void Particle::Emitter::Request(const std::string& triggerName) {
	SHEngine::ComputeTrigger* trigger = GetTrigger(triggerName);
	if (!trigger) {
		static Logger logger = GetLogger("Engine");
		logger->error("Particle::Emitter({})::Request: \"{}\" はCreateTriggerされていません", name_, triggerName);
		return;
	}
	// 引数を写し取っておく(この後にBindし直されても、このRequestはこの時点のバッファで実行する)
	requests_.push_back({ trigger, trigger->GetArguments() });
}

void Particle::Emitter::Release() {
	isReleased_ = true;
}

void Particle::Emitter::SetParentMatrix(const Matrix4x4& matrix) {
	processor_->SetParentMatrix(id_, matrix);
}

std::vector<SHEngine::GPUBuffer*> Particle::Emitter::GetBuffer() const {
	return {
		countBuffer_,
		indexList_,
		data_->positions, data_->scales, data_->colors
	};
}
