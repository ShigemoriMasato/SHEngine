#include "SandProcessor.h"
#include <imgui/imgui.h>

Sand::Processor::Processor(SHEngine::BufferContainer* container, Particle* particle, Grid* grid, ImGuiWindowManager* configure) : maxProcessCount_(particle->countNum) {
	auto createCO = [&](const std::string& name) {
		auto co = std::make_unique<SHEngine::ComputeObject>("SandSimulator::" + name);
		co->SetShader("Sand/System/" + name + ".CS.hlsl");
		return co;
		};

	//　定数確認用
	const GridConfig gridConfig;

	// 1フレームの実行順は Update を参照。
	// FrameInitialize → AcceptForce → Counter → SplitBlock → PrefixSum → AssignCell でセルごとに粒を振り分け、
	// Collider を Go / Back の2回1組で繰り返して衝突を解く
	ballShape_ = createCO("BallShape");

	subPosition_ = container->Create(BufferType::SRV_UAV, sizeof(float) * 3, particle->countNum);
	deltaTime_ = container->Create(BufferType::CBV, sizeof(float));
	seed_ = container->Create(BufferType::CBV, sizeof(uint32_t));
	ballShapeBuffer_ = container->Create(BufferType::CBV, sizeof(float) * 4);
	gravity_ = container->Create(BufferType::CBV, sizeof(Vector3));
	forceData_ = container->Create(BufferType::CBV, sizeof(Vector3));
	cellCountPerBlockBuffer_ = container->Create(BufferType::CBV, sizeof(uint32_t));
	colliderBuffer_ = container->Create(BufferType::CBV, sizeof(float) * 2);
	// (Threshold, Attenuation, Floor)
	commonUpdateData_ = { 0.0f, 0.75f, 0.0f };
	forceData_->CopyBuffer(&commonUpdateData_, sizeof(Vector3));
	gravity_->CopyBuffer(&gravityData_, sizeof(Vector3));

	ballShape_->SetExecuteNum(particle->countNum, 128);
	ballShape_->SetGPUBuffers(BufferType::CBV, 0, { particle->count, seed_, ballShapeBuffer_ });
	ballShape_->SetGPUBuffers(BufferType::UAV, 0, { particle->position, particle->force, particle->velocity });

	acceptForce_ = createCO("AcceptForce");
	acceptForce_->SetExecuteNum(particle->countNum, 128);
	acceptForce_->SetGPUBuffers(BufferType::CBV, 0, { particle->count, deltaTime_, forceData_, gravity_ });
	acceptForce_->SetGPUBuffers(BufferType::UAV, 0, { particle->position, particle->force, particle->velocity });

	frameInitialize_ = createCO("FrameInitialize");
	frameInitialize_->SetExecuteNum(gridConfig.cellCount, 128);
	frameInitialize_->SetGPUBuffers(BufferType::CBV, 0, { grid->gridConfig });
	frameInitialize_->SetGPUBuffers(BufferType::UAV, 0, { grid->particleCountInCell, grid->indexWriteBuffer });

	counter_ = createCO("Counter");
	// Counter / AssignCell は1スレッドで8粒を処理する
	counter_->SetExecuteNum(particle->countNum / 8 + 1, 128);
	counter_->SetGPUBuffers(BufferType::CBV, 0, { particle->count, grid->gridConfig });
	counter_->SetGPUBuffer(BufferType::SRV, 0, particle->position);
	counter_->SetGPUBuffer(BufferType::UAV, 0, grid->particleCountInCell);

	splitBlock_ = createCO("SplitBlock");
	splitBlock_->SetExecuteNum(gridConfig.cellCount, 128);
	splitBlock_->SetGPUBuffers(BufferType::CBV, 0, { grid->gridConfig, cellCountPerBlockBuffer_ });
	splitBlock_->SetGPUBuffers(BufferType::SRV, 0, { grid->particleCountInCell });
	splitBlock_->SetGPUBuffers(BufferType::UAV, 0, { grid->blockNumber });

	prefixSum_ = createCO("PrefixSum");
	prefixSum_->SetExecuteNum(gridConfig.cellCount, 128);
	prefixSum_->SetGPUBuffers(BufferType::CBV, 0, { grid->gridConfig, cellCountPerBlockBuffer_ });
	prefixSum_->SetGPUBuffers(BufferType::SRV, 0, { grid->blockNumber, grid->particleCountInCell });
	prefixSum_->SetGPUBuffers(BufferType::UAV, 0, { grid->beginIndexForCell });

	assignCell_ = createCO("AssignCell");
	assignCell_->SetExecuteNum(particle->countNum / 8 + 1, 128);
	assignCell_->SetGPUBuffers(BufferType::CBV, 0, { particle->count, grid->gridConfig });
	assignCell_->SetGPUBuffers(BufferType::SRV, 0, { particle->position, grid->beginIndexForCell });
	assignCell_->SetGPUBuffers(BufferType::UAV, 0, { grid->particleIndicesForCell, grid->indexWriteBuffer });

	// 同じシェーダーで、書き込み先を subPosition_ ↔ position で入れ替える(ピンポン)
	colliderGo_ = createCO("Collider");
	colliderGo_->SetExecuteNum(particle->countNum, 128);
	colliderGo_->SetGPUBuffers(BufferType::CBV, 0, { particle->count, particle->scale, grid->gridConfig, colliderBuffer_ });
	colliderGo_->SetGPUBuffers(BufferType::SRV, 0, { grid->particleIndicesForCell, grid->beginIndexForCell, grid->particleCountInCell, particle->position });
	colliderGo_->SetGPUBuffers(BufferType::UAV, 0, { subPosition_, particle->velocity });

	colliderBack_ = createCO("Collider");
	colliderBack_->SetExecuteNum(particle->countNum, 128);
	colliderBack_->SetGPUBuffers(BufferType::CBV, 0, { particle->count, particle->scale, grid->gridConfig, colliderBuffer_ });
	colliderBack_->SetGPUBuffers(BufferType::SRV, 0, { grid->particleIndicesForCell, grid->beginIndexForCell, grid->particleCountInCell, subPosition_ });
	colliderBack_->SetGPUBuffers(BufferType::UAV, 0, { particle->position, particle->velocity });

#ifdef USE_IMGUI
	configure->Add([&]() {
		ImGui::DragInt("Process Count", &processCount_, 128, 0, maxProcessCount_);
		ImGui::DragInt("Cell Count Per Block", &cellCountPerBlock_, 1, 1, 1024);
		ImGui::DragFloat("Threshold", &commonUpdateData_.x, 0.01f);
		ImGui::DragFloat("Attenuation", &commonUpdateData_.y, 0.01f);
		ImGui::DragFloat("Floor", &commonUpdateData_.z, 0.1f, 0.0f);
		ImGui::DragFloat3("Gravity", (float*)&gravityData_, 0.01f);

		}, "Common Update", "SandSimulator");

	configure->Add([&]() {
		ImGui::DragFloat("反発係数", &colliderData_.x, 0.01f);
		ImGui::DragFloat("摩擦係数", &colliderData_.y, 0.01f);
		}, "Collider", "SandSimulator");
#endif

	uint32_t seed = seedGenerator_(randomEngine_);
	seed_->CopyBuffer(&seed, sizeof(uint32_t));
}

void Sand::Processor::Initialize(SHEngine::ICommandContext* cc, Vector3 pos, float radius) {
	Vector4 ballSphereBuffer = { pos.x, pos.y, pos.z, radius };
	ballShapeBuffer_->CopyBuffer(&ballSphereBuffer, sizeof(float) * 4);
	ballShape_->SetExecuteNum(processCount_, 128);
	ballShape_->Execute(cc);
}

void Sand::Processor::Update(SHEngine::ICommandContext* cc, float deltaTime) {
	//値の更新
	uint32_t seed = seedGenerator_(randomEngine_);
	seed_->CopyBuffer(&seed, sizeof(uint32_t));
	deltaTime_->CopyBuffer(&deltaTime, sizeof(float));

	gravity_->CopyBuffer(&gravityData_, sizeof(Vector3));
	forceData_->CopyBuffer(&commonUpdateData_, sizeof(Vector3));
	cellCountPerBlockBuffer_->CopyBuffer(&cellCountPerBlock_, sizeof(uint32_t));
	colliderBuffer_->CopyBuffer(&colliderData_, sizeof(float) * 2);

	//実行数の調整
	acceptForce_->SetExecuteNum(processCount_, 128);
	counter_->SetExecuteNum(processCount_ / 8 + 1, 128);
	assignCell_->SetExecuteNum(processCount_ / 8 + 1, 128);
	colliderGo_->SetExecuteNum(processCount_, 128);
	colliderBack_->SetExecuteNum(processCount_, 128);

	frameInitialize_->Execute(cc);

	acceptForce_->Execute(cc);

	counter_->Execute(cc);
	splitBlock_->Execute(cc);

	cc->BeginTimeStamp("PrefixSum");
	prefixSum_->Execute(cc);
	cc->EndTimeStamp();

	assignCell_->Execute(cc);
	for (int i = 0; i < 5; ++i) {
		colliderGo_->Execute(cc);
		colliderBack_->Execute(cc);
	}

	timeConfig_.prefixSum = cc->GetTimeStampResult("PrefixSum");
}

void Sand::Processor::Save(BinaryManager* bin) const {
	bin->Register(commonUpdateData_);
	bin->Register(gravityData_);
	bin->Register(processCount_);
	bin->Register(cellCountPerBlock_);
	bin->Register(colliderData_);
}

void Sand::Processor::Load(BinaryManager* bin) {
	bin->Reverse(commonUpdateData_);
	bin->Reverse(gravityData_);
	bin->Reverse(processCount_);
	bin->Reverse(cellCountPerBlock_);
	bin->Reverse(colliderData_);
}
