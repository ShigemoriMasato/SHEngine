#include "InteractAreaRenderer.h"
#include <Tool/GpuProfiler/GpuProfileScope.h>
#include <Utility/MatrixFactory.h>
#include <algorithm>
#include <cmath>

namespace {
	constexpr float kTwoPi = 6.28318530718f;

	// ================- 粒の数 (シェーダーの同名の定数と合わせる) -================
	constexpr int kStrandCount = 7;			// 柱の縦線の本数
	constexpr int kPointsPerStrand = 190;	// 縦線1本の点の数
	constexpr int kDotsPerPoint = 3;		// 1点の粒 (太い粒 1 + 細いらせん 2)
	constexpr int kThreadCount = 120;		// 柱を囲む細い糸の本数
	constexpr int kPointsPerThread = 180;	// 糸1本の粒の数
	constexpr int kGuideSteps = 600;		// 誘導線の点の数

	// ================- 柱 -================
	/// @brief 状態ごとの目標値
	struct PillarTarget {
		float twist;		// 下端から上端までのねじれ角[rad]
		float spinSpeed;	// 回る速さ[rad/秒]
		float flare;		// 上の開き具合
		float closing;		// 頭上の閉じ具合
	};
	constexpr PillarTarget kFarTarget = { 1.7f, 0.3f, 0.45f, 0.0f };
	constexpr PillarTarget kLinkedTarget = { 4.7f, 1.6f, 0.1f, 0.0f };
	constexpr PillarTarget kInsideTarget = { 0.0f, 0.45f, 0.0f, 1.0f };

	constexpr float kFollowRate = 5.0f;			// 回る速さ・開き・閉じの追従
	constexpr float kWhiteInRate = 3.5f;		// 白くなる速さ
	constexpr float kWhiteOutRate = 9.0f;		// 色が戻る速さ
	constexpr float kTwistStiffness = 70.0f;	// ねじれのばね。少し行き過ぎて戻る強さにする
	constexpr float kTwistDamping = 11.0f;
	constexpr float kInteractSpinKick = 15.0f;	// 中で押した瞬間に加える回転の速さ[rad/秒]
	constexpr float kWaitColorRate = 3.0f;		// 状態の色が移り変わる速さ。押したときの回転が落ちるのに合わせる
	constexpr float kPulseSpeed = 0.55f;		// 柱を昇る光の速さ
	constexpr float kPulseInterval = 1.4f;		// 柱を昇る光の間隔

	// ================- 誘導線 -================
	constexpr float kGuideFadeRatio = 0.25f;	// 出始めてからはっきり見えるまでの距離 (つながる距離に対する割合)
	constexpr float kGuideSpacing = 0.1f;		// 点の間隔。長すぎて点が足りないときは広げる
	constexpr float kGuideFollowRate = 10.0f;
	constexpr float kGuideSpinSpeed = 6.0f;

	/// @brief フレームレートに依存しない追従
	float Follow(float current, float target, float rate, float deltaTime) {
		return current + (target - current) * (1.0f - std::exp(-rate * deltaTime));
	}

	Vector4 LerpColor(const Vector4& a, const Vector4& b, float t) {
		return { a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t, a.z + (b.z - a.z) * t, a.w + (b.w - a.w) * t };
	}
}

InteractAreaRenderer::InteractAreaRenderer(ParticleSystem* particleSystem)
	: particleSystem_(particleSystem) {
}

InteractAreaRenderer::~InteractAreaRenderer() {
	// 実際の解放は次の ParticleSystem::Update で行われる
	for (Pillar& pillar : pillars_) {
		pillar.emitter->Release();
		pillar.curtainEmitter->Release();
	}
	if (guideEmitter_) {
		guideEmitter_->Release();
	}
}

void InteractAreaRenderer::Initialize(const InteractAreaSystem& system, ICC* icc) {
	GpuProfileScope profileScope("InteractArea");

	// ================- 誘導線 -================
	if (!guideEmitter_) {
		guideEmitter_ = particleSystem_->CreateEmitter(kGuideSteps * kDotsPerPoint, icc, "InteractGuide");
		// 粒はワールド座標で置く
		guideEmitter_->SetParentMatrix(Matrix4x4::Identity());
		guideConfigBuffer_ = guideEmitter_->GetBufferContainer()->Create(
			BufferType::CBV, sizeof(GuideGPUConfig), 1, BufferNum::MatchSwapChain, "GuideConfig");
		SetupGraph(guideEmitter_, "Particle/InteractArea/Guide.CS.hlsl", "GuideConfig", guideConfigBuffer_, false);
	}
	guideIndex_ = -1;
	guideAlpha_ = 0.0f;

	// ================- 柱 -================
	const std::vector<InteractAreaSystem::Area>& areas = system.GetAreas();
	while (pillars_.size() < areas.size()) {
		Pillar pillar;
		pillar.emitter = particleSystem_->CreateEmitter(kStrandCount * kPointsPerStrand * kDotsPerPoint, icc, "InteractPillar");
		pillar.configBuffer = pillar.emitter->GetBufferContainer()->Create(
			BufferType::CBV, sizeof(PillarGPUConfig), 1, BufferNum::MatchSwapChain, "PillarConfig");
		SetupGraph(pillar.emitter, "Particle/InteractArea/Pillar.CS.hlsl", "PillarConfig", pillar.configBuffer, true);

		pillar.curtainEmitter = particleSystem_->CreateEmitter(kThreadCount * kPointsPerThread, icc, "InteractCurtain");
		SetupGraph(pillar.curtainEmitter, "Particle/InteractArea/Curtain.CS.hlsl", "PillarConfig", pillar.configBuffer, true);

		pillars_.push_back(pillar);
	}
	for (size_t i = 0; i < areas.size(); ++i) {
		const bool waiting = areas[i].state == InteractAreaSystem::State::WaitInitialize;
		PillarState state;
		state.twist = kFarTarget.twist;
		state.spinSpeed = kFarTarget.spinSpeed;
		state.flare = kFarTarget.flare;
		state.closing = kFarTarget.closing;
		state.wait = waiting ? 1.0f : 0.0f;
		pillars_[i].state = state;
		pillars_[i].resetPart = true;
	}
}

void InteractAreaRenderer::SetupGraph(Particle::Emitter* emitter, const char* shaderName, const char* configName, SHEngine::GPUBuffer* configBuffer, bool usePartStates) {
	SHEngine::ComputeTrigger* trigger = emitter->SetUpdateGraph("Update");
	trigger->Bind(configName, configBuffer);
	if (usePartStates) {
		trigger->Bind("PartStates", emitter->GetBufferContainer()->Create(
			BufferType::SRV_UAV, sizeof(PartState), emitter->GetParticleCount(), BufferNum::Single, "PartStates"));
	}

	// 保存されたグラフか、先に作られた柱が組み立てたグラフがあればそれを使う
	SHEngine::ComputeGraph* graph = trigger->GetGraph();
	if (graph && graph->HasNoDispatch()) {
		const SHEngine::GraphNodeID id = graph->AppendDispatch(shaderName, "Particles");
		graph->ConnectArgument(id, SHEngine::SlotRequest::Type::CBV, 1, configName);
		if (usePartStates) {
			graph->ConnectArgument(id, SHEngine::SlotRequest::Type::UAV, 4, "PartStates");
		}
	}
}

void InteractAreaRenderer::Update(float deltaTime, const InteractAreaSystem& system, const Vector3& targetPosition) {
	// 処理落ちしたフレームでばねが暴れないようにする
	deltaTime = std::clamp(deltaTime, 0.0f, 0.05f);
	pulse_ = std::fmod(pulse_ + kPulseSpeed * deltaTime, kPulseInterval);

	const std::vector<InteractAreaSystem::Area>& areas = system.GetAreas();

	// 線が届く距離にあるエリア
	const int linkedIndex = system.GetCurrentIndex();

	for (size_t i = 0; i < pillars_.size(); ++i) {
		const bool waiting = areas[i].state == InteractAreaSystem::State::WaitInitialize;
		const bool linked = static_cast<int>(i) == linkedIndex;
		UpdatePillarState(pillars_[i].state, deltaTime, waiting, linked,
			linked && system.IsCurrentInside(), linked && system.IsCurrentInteracted());
		UploadPillar(pillars_[i], deltaTime, areas[i].shape, system.GetConfig(), targetPosition);
	}

	UpdateGuide(deltaTime, system, targetPosition, linkedIndex);
}

void InteractAreaRenderer::UpdatePillarState(PillarState& state, float deltaTime, bool waiting, bool linked, bool inside, bool interacted) {
	if (interacted) {
		state.spinSpeed += kInteractSpinKick;
	}
	state.spin = std::fmod(state.spin + state.spinSpeed * deltaTime, kTwoPi);

	const PillarTarget& target = inside ? kInsideTarget : linked ? kLinkedTarget : kFarTarget;
	state.spinSpeed = Follow(state.spinSpeed, target.spinSpeed, kFollowRate, deltaTime);
	state.flare = Follow(state.flare, target.flare, kFollowRate, deltaTime);
	state.closing = Follow(state.closing, target.closing, kFollowRate, deltaTime);
	state.white = Follow(state.white, inside ? 1.0f : 0.0f, inside ? kWhiteInRate : kWhiteOutRate, deltaTime);
	state.wait = Follow(state.wait, waiting ? 1.0f : 0.0f, kWaitColorRate, deltaTime);

	// ねじれだけはばねで動かし、止まるときの「カチッ」とした揺り戻しを出す
	state.twistVelocity += ((target.twist - state.twist) * kTwistStiffness - state.twistVelocity * kTwistDamping) * deltaTime;
	state.twist += state.twistVelocity * deltaTime;
}

InteractAreaSystem::ColorPreset InteractAreaRenderer::GetColors(const InteractAreaSystem::Config& config, const PillarState& state) {
	const InteractAreaSystem::ColorPreset& active = config.activeColors;
	const InteractAreaSystem::ColorPreset& wait = config.waitInitializeColors;
	return {
		LerpColor(active.outsideColor, wait.outsideColor, state.wait),
		LerpColor(active.insideColor, wait.insideColor, state.wait),
		LerpColor(active.nearColor, wait.nearColor, state.wait),
	};
}

void InteractAreaRenderer::UploadPillar(Pillar& pillar, float deltaTime, const CylinderShape& shape, const InteractAreaSystem::Config& config, const Vector3& targetPosition) const {
	// 粒は、エリアの底の中心を原点にして置く
	const Vector3 center = shape.GetPivot();
	const Vector3 origin = { center.x, shape.GetBottomY(), center.z };
	const Matrix4x4 world = Matrix::MakeTranslationMatrix(origin);
	pillar.emitter->SetParentMatrix(world);
	pillar.curtainEmitter->SetParentMatrix(world);

	PillarGPUConfig gpu{};
	gpu.radius = shape.GetRadius();
	gpu.height = shape.GetTopY() - shape.GetBottomY();
	gpu.spin = pillar.state.spin;
	gpu.twist = pillar.state.twist;
	gpu.flare = pillar.state.flare;
	gpu.closing = pillar.state.closing;
	gpu.white = pillar.state.white;
	gpu.pulse = pulse_;
	// シェーダー側は粒と同じく、エリアの底の中心からの相対座標で扱う
	gpu.targetPosition = targetPosition - origin;
	const InteractAreaSystem::ColorPreset colors = GetColors(config, pillar.state);
	gpu.outsideColor = colors.outsideColor;
	gpu.insideColor = colors.insideColor;
	gpu.nearColor = colors.nearColor;
	gpu.deltaTime = deltaTime;
	gpu.resetPart = pillar.resetPart ? 1 : 0;
	pillar.resetPart = false;
	pillar.configBuffer->CopyBuffer(&gpu, sizeof(gpu));
}

void InteractAreaRenderer::UpdateGuide(float deltaTime, const InteractAreaSystem& system, const Vector3& targetPosition, int desired) {
	guidePhase_ = std::fmod(guidePhase_ + kGuideSpinSpeed * deltaTime, kTwoPi);

	// つなぎ先が変わるときは、一度消えてからつなぎ直す
	if (guideIndex_ != desired && guideAlpha_ < 0.02f) {
		guideIndex_ = desired;
	}

	GuideGPUConfig gpu{};
	gpu.start = targetPosition;
	gpu.end = targetPosition;
	gpu.phase = guidePhase_;
	gpu.spacing = kGuideSpacing;

	float targetAlpha = 0.0f;
	if (guideIndex_ >= 0) {
		const InteractAreaSystem::Area& area = system.GetAreas()[guideIndex_];
		const float range = system.GetLinkDistance(area);
		gpu.end = InteractAreaSystem::GetNearestPointOnAxis(area.shape, targetPosition);
		gpu.spacing = std::max(kGuideSpacing, range / static_cast<float>(kGuideSteps));
		const PillarState& state = pillars_[guideIndex_].state;
		const InteractAreaSystem::ColorPreset colors = GetColors(system.GetConfig(), state);
		gpu.color = LerpColor(colors.outsideColor, colors.insideColor, state.white);
		if (guideIndex_ == desired) {
			const float distance = (gpu.end - gpu.start).Length();
			// つながる距離の内側に入るほど濃くなる。境界から range * kGuideFadeRatio の幅でフェードする
			targetAlpha = std::clamp((range - distance) / (range * kGuideFadeRatio), 0.0f, 1.0f);
		}
	}
	guideAlpha_ = Follow(guideAlpha_, targetAlpha, kGuideFollowRate, deltaTime);
	gpu.alpha = guideAlpha_;
	guideConfigBuffer_->CopyBuffer(&gpu, sizeof(gpu));
}
