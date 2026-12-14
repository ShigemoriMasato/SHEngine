#include "FieldEmit.h"
#include "EmitFuncUtility.h"
#include <algorithm>
#include <cmath>
#include <random>

namespace {
	// 1方向の粒の数の上限 (掛け算で溢れないようにする)
	constexpr uint32_t kMaxCountPerAxis = 65535;
}

void Particle::FieldEmit::CalculateGridCount(const Desc& desc, uint32_t& countX, uint32_t& countZ) {
	const float spacing = (std::max)(desc.spacing, 1e-4f);
	auto count = [&](float halfSize) {
		const float n = std::floor((std::max)(halfSize, 0.0f) * 2.0f / spacing) + 1.0f;
		return uint32_t(std::clamp(n, 1.0f, float(kMaxCountPerAxis)));
	};
	countX = count(desc.halfSize.x);
	countZ = count(desc.halfSize.y);
}

bool Particle::FieldEmit::SetupFieldEmit(SHEngine::ComputeTrigger* trigger, SHEngine::BufferContainer* container,
	const Desc& desc, Info* info) {
	if (!trigger || !container) {
		return false;
	}

	const auto& counts = trigger->GetArguments().counts;
	const auto particlesIt = counts.find("Particles");
	if (particlesIt == counts.end()) {
		return false;
	}
	const uint32_t capacity = particlesIt->second;

	uint32_t countX = 0;
	uint32_t countZ = 0;
	CalculateGridCount(desc, countX, countZ);
	const uint64_t required = uint64_t(countX) * uint64_t(countZ);
	const uint32_t placed = uint32_t((std::min)(required, uint64_t(capacity)));

	if (info) {
		info->capacity = capacity;
		info->countX = countX;
		info->countZ = countZ;
		info->placedCount = placed;
		info->truncated = required > capacity;
	}

	// シェーダーの Config と同じレイアウト
	struct EmitConfig {
		uint32_t countX;
		uint32_t countZ;
		uint32_t placedCount;
		uint32_t seed;

		Vector3 center;
		float spacing;

		float jitter;
		float heightJitter;
		float scale;
		float padding;

		Vector4 color;
	};
	static_assert(sizeof(EmitConfig) == 64, "Field.CS.hlsl の Config と合わせる");
	static std::random_device seedDevice;

	EmitConfig config{};
	config.countX = countX;
	config.countZ = countZ;
	config.placedCount = placed;
	config.seed = desc.seed != 0 ? desc.seed : seedDevice();
	config.center = desc.center;
	config.spacing = (std::max)(desc.spacing, 1e-4f);
	config.jitter = std::clamp(desc.jitter, 0.0f, 1.0f);
	config.heightJitter = (std::max)(desc.heightJitter, 0.0f);
	config.scale = (std::max)(desc.particleScale, 0.0f);
	config.color = desc.color;

	auto* configBuffer = Particle::EmitFunc::ReuseOrCreate(trigger, container, BufferType::CBV, sizeof(EmitConfig), 1, "FieldEmitConfig", "FieldEmitConfig");
	configBuffer->CopyBuffer(&config, sizeof(config));

	// b0: パーティクル数, t0: indexList, u0~u3: position/rotation/scale/color は trigger に既定として割り当て済みのものを使う
	trigger->Bind("FieldEmitConfig", configBuffer);

	// 保存データ(ComputeGraphウィンドウで編集・保存したもの)がなければ既定のグラフを作る
	// 余りの粒を隠すため、全ての粒 ("Particles") に対して実行する
	if (SHEngine::ComputeGraph* graph = trigger->GetGraph(); graph->HasNoDispatch()) {
		auto id = graph->AppendDispatch("Particle/EmitFunc/Field.CS.hlsl", "Particles");
		graph->ConnectArgument(id, SHEngine::SlotRequest::Type::CBV, 1, "FieldEmitConfig");
	}

	// 実行は呼び出し側に任せる(Emitter::Request / ComputeTrigger::Fire)
	return true;
}
