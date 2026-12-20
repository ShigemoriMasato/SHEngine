#include "OceanSystem.h"
#include <Tool/GpuProfiler/GpuProfileScope.h>
#include <Utility/Operator.h>
#include <algorithm>
#include <cmath>

namespace {

	// 1スレッドグループのスレッド数 (OceanCommon.hlsli の OCEAN_THREADS と合わせる)
	constexpr int kThreadGroupSize = 128;
	// 1回のASスレッドが受け持つ粒の数 (Ocean.AS / Ocean.MS と合わせる)
	constexpr uint32_t kParticlesPerASThread = 16 * 64;

	constexpr const char* kShaderDir = "Ocean/";

	// 引き伸ばす長さの上限 (粒の大きさの何倍か)
	constexpr float kSurfaceMaxStretch = 5.0f;
	constexpr float kSprayMaxStretch = 10.0f;

	// これより速い動きは、瞬間移動とみなして水を動かさない [m/s]
	constexpr float kTeleportSpeed = 150.0f;
	// 物体が水面を横切っているかを、軸の上のこの数の点で調べる
	constexpr int kBodySamples = 9;

	uint32_t TakeWhole(float& value) {
		const float whole = std::floor(value);
		value -= whole;
		return uint32_t(whole);
	}

}

OceanSystem::OceanSystem(SHEngine::BufferContainer* parent, const BuildConfig& buildConfig, const std::string& profileName)
	: buildConfig_(buildConfig)
	, profileName_(profileName) {
	container_ = parent->CreateChild("Ocean");
	CreateBuffers();
	CreatePasses();

	CreateRenderer(surfaceRenderer_, surfaceDrawBuffer_, surfacePositions_, surfaceVelocities_, surfaceColors_, buildConfig_.surfaceCount);
	CreateRenderer(sprayRenderer_, sprayDrawBuffer_, sprayPositions_, sprayVelocities_, sprayColors_, buildConfig_.sprayCount);
}

// ============================================================
// 作成
// ============================================================

void OceanSystem::CreateBuffers() {
	auto createCBV = [&](size_t size, const char* name) {
		return container_->Create(BufferType::CBV, size, 1, BufferNum::MatchSwapChain, name);
		};
	configBuffer_ = createCBV(sizeof(GPUConfig), "OceanConfig");
	bodyBuffer_ = createCBV(sizeof(GPUBody) * kMaxBodies, "OceanBodies");
	cameraBuffer_ = createCBV(sizeof(CameraData), "OceanCamera");
	surfaceDrawBuffer_ = createCBV(sizeof(DrawConfig), "SurfaceDrawConfig");
	sprayDrawBuffer_ = createCBV(sizeof(DrawConfig), "SprayDrawConfig");

	// 前のフレームから引き継ぐので、フレームごとに分けない
	auto create = [&](size_t stride, uint32_t num, const char* name) {
		return container_->Create(BufferType::SRV_UAV, stride, num, BufferNum::Single, name);
		};
	const uint32_t cells = buildConfig_.gridSize * buildConfig_.gridSize;
	stateA_ = create(sizeof(Vector3), cells, "StateA");
	stateB_ = create(sizeof(Vector3), cells, "StateB");
	impulses_ = create(sizeof(int32_t), cells, "Impulses");

	surfaceMotions_ = create(sizeof(Vector4), buildConfig_.surfaceCount, "SurfaceMotions");
	surfacePositions_ = create(sizeof(Vector4), buildConfig_.surfaceCount, "SurfacePositions");
	surfaceVelocities_ = create(sizeof(Vector4), buildConfig_.surfaceCount, "SurfaceVelocities");
	surfaceColors_ = create(sizeof(Vector4), buildConfig_.surfaceCount, "SurfaceColors");

	sprayPositions_ = create(sizeof(Vector4), buildConfig_.sprayCount, "SprayPositions");
	sprayVelocities_ = create(sizeof(Vector4), buildConfig_.sprayCount, "SprayVelocities");
	sprayColors_ = create(sizeof(Vector4), buildConfig_.sprayCount, "SprayColors");
}

std::unique_ptr<SHEngine::ComputeObject> OceanSystem::CreateCompute(const std::string& shader, uint32_t count, bool useBodies) {
	auto compute = std::make_unique<SHEngine::ComputeObject>(kShaderDir + shader);
	compute->Initialize();
	compute->SetShader(kShaderDir + shader + ".CS.hlsl");
	compute->SetGPUBuffer(BufferType::CBV, 0, configBuffer_);
	if (useBodies) {
		compute->SetGPUBuffer(BufferType::CBV, 1, bodyBuffer_);
	}
	compute->SetExecuteNum(int(count), kThreadGroupSize);
	return compute;
}

void OceanSystem::CreatePasses() {
	const uint32_t cells = buildConfig_.gridSize * buildConfig_.gridSize;

	clearGrid_ = CreateCompute("ClearGrid", cells, false);
	clearGrid_->SetGPUBuffers(BufferType::UAV, 0, { stateA_, stateB_, impulses_ });

	clearParticles_ = CreateCompute("ClearParticles", std::max(buildConfig_.surfaceCount, buildConfig_.sprayCount), false);
	clearParticles_->SetGPUBuffers(BufferType::UAV, 0, { surfaceMotions_, sprayPositions_, sprayVelocities_, sprayColors_ });

	addForce_ = CreateCompute("AddForce", cells, true);
	addForce_->SetGPUBuffers(BufferType::UAV, 0, { stateA_, impulses_ });

	waveAtoB_ = CreateCompute("Wave", cells, false);
	waveAtoB_->SetGPUBuffer(BufferType::SRV, 0, stateA_);
	waveAtoB_->SetGPUBuffer(BufferType::UAV, 0, stateB_);

	waveBtoA_ = CreateCompute("Wave", cells, false);
	waveBtoA_->SetGPUBuffer(BufferType::SRV, 0, stateB_);
	waveBtoA_->SetGPUBuffer(BufferType::UAV, 0, stateA_);

	updateSurface_ = CreateCompute("UpdateSurface", buildConfig_.surfaceCount, true);
	updateSurface_->SetGPUBuffer(BufferType::SRV, 0, stateA_);
	updateSurface_->SetGPUBuffers(BufferType::UAV, 0, { surfaceMotions_, surfacePositions_, surfaceVelocities_, surfaceColors_ });

	// 実行する数は毎フレーム変わる
	emitSpray_ = CreateCompute("EmitSpray", 1, true);
	emitSpray_->SetGPUBuffer(BufferType::SRV, 0, stateA_);
	emitSpray_->SetGPUBuffers(BufferType::UAV, 0, { sprayPositions_, sprayVelocities_ });

	updateSpray_ = CreateCompute("UpdateSpray", buildConfig_.sprayCount, true);
	updateSpray_->SetGPUBuffer(BufferType::SRV, 0, stateA_);
	updateSpray_->SetGPUBuffers(BufferType::UAV, 0, { sprayPositions_, sprayVelocities_, sprayColors_, impulses_ });
}

void OceanSystem::CreateRenderer(std::unique_ptr<SHEngine::MeshRenderer>& renderer, SHEngine::GPUBuffer* drawConfig,
	SHEngine::GPUBuffer* positions, SHEngine::GPUBuffer* velocities, SHEngine::GPUBuffer* colors, uint32_t count) {
	renderer = std::make_unique<SHEngine::MeshRenderer>();
	renderer->SetAS("Mesh/Ocean/Ocean.AS.hlsl");
	renderer->SetMS("Mesh/Ocean/Ocean.MS.hlsl");
	renderer->SetPS("Game/Ocean.PS.hlsl");
	// 色 (SV_TARGET) とブラーマスク (SV_TARGET1)
	renderer->SetBlendState(SHEngine::PSO::BlendStateID::Normal, 0);
	renderer->SetBlendState(SHEngine::PSO::BlendStateID::Normal, 1);
	renderer->SetMSBuffers(BufferType::CBV, 0, { drawConfig, cameraBuffer_ });
	renderer->SetMSBuffers(BufferType::SRV, 0, { positions, velocities, colors });
	renderer->SetDispatchGroup((count + kParticlesPerASThread - 1) / kParticlesPerASThread);
}

// ============================================================
// 物体
// ============================================================

void OceanSystem::Reset() {
	needsClear_ = true;
	revealRadius_ = 0.0f;
	sprayTimer_ = 0.0f;
	emitOffset_ = 0;
	for (BodyState& state : bodies_) {
		state = {};
	}
}

void OceanSystem::SetBody(uint32_t index, const Body& body) {
	if (index >= kMaxBodies) {
		return;
	}
	bodies_[index].current = body;
	bodies_[index].enabled = true;
}

void OceanSystem::RemoveBody(uint32_t index) {
	if (index < kMaxBodies) {
		bodies_[index] = {};
	}
}

void OceanSystem::UpdateBodies(float deltaTime) {
	gpuConfig_.bodyCount = 0;
	gpuConfig_.emitCount = 0;

	// 1フレームに出せる数。多すぎると、飛んでいる途中の粒を上書きしてしまう
	uint32_t emitBudget = buildConfig_.sprayCount / 32;

	for (BodyState& state : bodies_) {
		if (!state.enabled) {
			continue;
		}

		GPUBody& gpu = gpuBodies_[gpuConfig_.bodyCount++];
		gpu = {};
		const Body& body = state.current;
		gpu.start = body.start;
		gpu.end = body.end;
		gpu.radius = std::max(body.radius, 0.01f);

		if (state.hasPrevious && deltaTime > 1.0e-5f) {
			gpu.startVelocity = (body.start - state.previous.start) / deltaTime;
			gpu.endVelocity = (body.end - state.previous.end) / deltaTime;
			if (std::max(gpu.startVelocity.Length(), gpu.endVelocity.Length()) > kTeleportSpeed) {
				gpu.startVelocity = {};
				gpu.endVelocity = {};
			}
		}
		state.previous = body;
		state.hasPrevious = true;

		// ---- どれだけ水面を横切り、どれだけ水から出ているか ----
		const float waterLevel = config_.center.y;
		// うねりで水面が上下する分の余裕
		const float crossRange = gpu.radius + config_.swellHeight + 0.3f;
		int crossing = 0;
		int above = 0;
		bool submerged = false;
		float crossingSpeed = 0.0f;
		for (int i = 0; i < kBodySamples; ++i) {
			const float t = float(i) / float(kBodySamples - 1);
			const float height = body.start.y + (body.end.y - body.start.y) * t - waterLevel;
			if (std::abs(height) < crossRange) {
				++crossing;
				crossingSpeed += (gpu.startVelocity + (gpu.endVelocity - gpu.startVelocity) * t).Length();
			}
			if (height + gpu.radius > 0.0f) {
				++above;
			}
			submerged |= height < 0.0f;
		}

		const float length = (body.end - body.start).Length() + 2.0f * gpu.radius;
		const bool canEmit = revealRadius_ > 0.0f;

		// しぶき: 横切る長さと速さに比例させる
		if (canEmit && crossing > 0) {
			const float speed = std::max(crossingSpeed / float(crossing) - config_.splashMinSpeed, 0.0f);
			const float crossingLength = std::max(length * float(crossing) / float(kBodySamples), 2.0f * gpu.radius);
			state.splashRemainder += config_.splashRate * crossingLength * speed * deltaTime;
		}

		// 滴り: 水に浸かると濡れ、出ると少しずつ乾く
		state.wetness = submerged ? 1.0f : std::max(state.wetness - deltaTime / std::max(config_.dripTime, 0.01f), 0.0f);
		if (canEmit && above > 0) {
			state.dripRemainder += config_.dripRate * length * float(above) / float(kBodySamples) * state.wetness * deltaTime;
		}

		const uint32_t splash = TakeWhole(state.splashRemainder);
		const uint32_t drip = TakeWhole(state.dripRemainder);
		gpu.splashCount = std::min(splash, emitBudget);
		emitBudget -= gpu.splashCount;
		gpu.dripCount = std::min(drip, emitBudget);
		emitBudget -= gpu.dripCount;
		gpuConfig_.emitCount += gpu.splashCount + gpu.dripCount;
	}
}

// ============================================================
// 更新・描画
// ============================================================

void OceanSystem::Update(float deltaTime, ICC* icc) {
	deltaTime = std::clamp(deltaTime, 0.0f, 0.05f);

	// 中心から広がって現れ、縁から消える
	const float maxRadius = std::max(config_.areaRadius, 1.0f);
	revealRadius_ += (visible_ ? config_.expandSpeed : -config_.shrinkSpeed) * deltaTime;
	revealRadius_ = std::clamp(revealRadius_, 0.0f, maxRadius);

	// 見えていない間も物体の速度は追い続ける (現れた瞬間に大きな速度にならないようにする)
	UpdateBodies(deltaTime);

	// 海が消えた後も、飛んでいる飛沫がなくなるまでは続ける
	sprayTimer_ = gpuConfig_.emitCount > 0 ? config_.sprayLife : std::max(sprayTimer_ - deltaTime, 0.0f);
	active_ = revealRadius_ > 0.0f || sprayTimer_ > 0.0f;
	if (!active_) {
		return;
	}

	UploadConfig(deltaTime);

	GpuTimeScope profile(icc, profileName_);
	if (needsClear_) {
		needsClear_ = false;
		clearGrid_->Execute(icc);
		clearParticles_->Execute(icc);
	}
	{
		GpuTimeScope scope(icc, "波");
		addForce_->Execute(icc);
		waveAtoB_->Execute(icc);
		waveBtoA_->Execute(icc);
	}
	{
		GpuTimeScope scope(icc, "海面の粒");
		updateSurface_->Execute(icc);
	}
	{
		GpuTimeScope scope(icc, "飛沫");
		if (gpuConfig_.emitCount > 0) {
			emitSpray_->SetExecuteNum(int(gpuConfig_.emitCount), kThreadGroupSize);
			emitSpray_->Execute(icc);
		}
		updateSpray_->Execute(icc);
	}
}

void OceanSystem::UploadConfig(float deltaTime) {
	const Config& c = config_;
	GPUConfig& gpu = gpuConfig_;
	const float areaRadius = std::max(c.areaRadius, 1.0f);

	// float の精度が落ちないよう、一定で巻き戻す (模様が一瞬変わるだけ)
	time_ = std::fmod(time_ + deltaTime, 3600.0f);
	currentOffset_.x = std::fmod(currentOffset_.x + c.currentX * deltaTime, 2.0f * areaRadius);
	currentOffset_.y = std::fmod(currentOffset_.y + c.currentZ * deltaTime, 2.0f * areaRadius);

	gpu.gridSize = buildConfig_.gridSize;
	gpu.cellSize = 2.0f * areaRadius / float(buildConfig_.gridSize);
	gpu.deltaTime = deltaTime;
	gpu.time = time_;

	gpu.center = { c.center.x, c.center.z };
	gpu.waterLevel = c.center.y;
	gpu.waveSpeed = c.waveSpeed;

	gpu.waveDamping = c.waveDamping;
	gpu.waveRestore = c.waveRestore;
	gpu.swellHeight = c.swellHeight;
	gpu.swellLength = c.swellLength;

	gpu.swellSpeed = c.swellSpeed;
	gpu.revealRadius = revealRadius_;
	gpu.areaRadius = areaRadius;
	gpu.edgeFade = c.edgeFade;

	gpu.bodyPush = c.bodyPush;
	gpu.bodyPushRange = c.bodyPushRange;
	gpu.maxWaveHeight = c.maxWaveHeight;
	gpu.foamGain = c.foamGain;

	gpu.foamDecay = c.foamDecay;
	gpu.surfaceCount = buildConfig_.surfaceCount;
	gpu.surfaceSize = c.surfaceSize;
	gpu.surfaceSpring = c.surfaceSpring;

	gpu.surfaceDamping = c.surfaceDamping;
	gpu.surfaceDrag = c.surfaceDrag;
	gpu.surfaceSlope = c.surfaceSlope;
	gpu.surfaceTurbulence = c.surfaceTurbulence;

	gpu.deepColor = c.deepColor;
	gpu.spraySize = c.spraySize;
	gpu.crestColor = c.crestColor;
	gpu.sprayLife = c.sprayLife;
	gpu.foamColor = c.foamColor;
	gpu.gravity = c.gravity;

	gpu.sprayDrag = c.sprayDrag;
	gpu.sprayTurbulence = c.sprayTurbulence;
	gpu.turbulenceScale = c.turbulenceScale;
	gpu.sprayFriction = c.sprayFriction;

	gpu.sprayCount = buildConfig_.sprayCount;
	gpu.emitOffset = emitOffset_;
	gpu.seed = ++frame_;
	emitOffset_ = (emitOffset_ + gpu.emitCount) % buildConfig_.sprayCount;

	gpu.splashUp = c.splashUp;
	gpu.splashOut = c.splashOut;
	gpu.splashCarry = c.splashCarry;
	gpu.splashRandom = c.splashRandom;

	gpu.currentOffset = currentOffset_;
	gpu.impactStrength = c.impactStrength;

	configBuffer_->CopyBuffer(&gpu, sizeof(GPUConfig));
	bodyBuffer_->CopyBuffer(gpuBodies_.data(), sizeof(GPUBody) * gpuBodies_.size());
}

void OceanSystem::Draw(DCC* dcc) {
	if (!active_ || !camera_) {
		return;
	}

	CameraData camera;
	camera.vpMatrix = camera_->GetVPMatrix();
	camera.billboardMatrix = camera_->GetBillboardMatrix();
	cameraBuffer_->CopyBuffer(&camera, sizeof(CameraData));

	const DrawConfig surface = { buildConfig_.surfaceCount, config_.surfaceStretch, kSurfaceMaxStretch };
	surfaceDrawBuffer_->CopyBuffer(&surface, sizeof(DrawConfig));
	const DrawConfig spray = { buildConfig_.sprayCount, config_.sprayStretch, kSprayMaxStretch };
	sprayDrawBuffer_->CopyBuffer(&spray, sizeof(DrawConfig));

	if (revealRadius_ > 0.0f) {
		GpuTimeScope scope(dcc, profileName_ + "/[描画] 海面");
		surfaceRenderer_->Draw(dcc);
	}
	if (sprayTimer_ > 0.0f) {
		GpuTimeScope scope(dcc, profileName_ + "/[描画] 飛沫");
		sprayRenderer_->Draw(dcc);
	}
}
