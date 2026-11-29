#include "PathEmit.h"
#include "EmitFuncUtility.h"
#include "InnerModel.h"
#include <Assets/Model/ModelManager.h>
#include <Assets/Texture/TextureManager.h>
#include <Tool/Logger/Logger.h>
#include <Utility/MatrixFactory.h>

#include <algorithm>
#include <cmath>
#include <map>
#include <numbers>
#include <random>
#include <vector>

namespace {

	constexpr float kDegToRad = std::numbers::pi_v<float> / 180.0f;
	constexpr uint32_t kNoTexture = 0xFFFFFFFFu;

	enum PartFlag : uint32_t {
		kPartFlagInvert = 1u << 0,
		kPartFlagFlipX = 1u << 1,
		kPartFlagFlipY = 1u << 2,
		kPartFlagBend = 1u << 3,
	};

	/// @brief PathCommon.hlsli の PathEmitConfig と同じ並び
	struct GPUConfig {
		uint32_t frameCount;
		uint32_t closed;
		float pathLength;
		float frameSpacing;

		uint32_t seed;
		uint32_t maxAttempts;
		float particleScale;
		uint32_t continuousPartCount;

		uint32_t continuousParticleCount;
		uint32_t periodicPartCount;
		uint32_t periodicParticleCount;
		uint32_t padding;
	};
	static_assert(sizeof(GPUConfig) == 48, "PathEmitConfig は 48 byte");

	/// @brief PathCommon.hlsli の PathEmitPart と同じ並び
	struct GPUPart {
		uint32_t particleOffset;
		uint32_t particleCount;
		uint32_t textureIndex;
		uint32_t flags;

		float begin;
		float end;
		float interval;
		uint32_t sampleOffset;

		uint32_t samplesPerInstance;
		uint32_t channel;
		float threshold;
		float padding0;

		Vector2 offset;
		Vector2 size;

		float rotationCos;
		float rotationSin;
		float padding1[2];

		Vector4 color;
	};
	static_assert(sizeof(GPUPart) == 96, "PathEmitPart は 96 byte");

	const Logger& GetPathEmitLogger() {
		static const Logger logger = GetLogger("Engine");
		return logger;
	}

	/// @brief 連続の部品のマスク(読み込み済みのテクスチャのバインドレス番号)。見つからなければ kNoTexture
	uint32_t FindMaskTexture(SHEngine::TextureManager* textureManager, const std::string& path, bool& outMissing) {
		outMissing = false;
		if (path.empty()) {
			return kNoTexture;
		}
		if (textureManager) {
			const SHEngine::TextureData* texture = textureManager->GetTextureData(path);
			// 見つからない場合はエラーテクスチャが返る
			if (texture && texture->GetFilePath() == path && texture->GetHandle() >= 0) {
				return uint32_t(texture->GetHandle());
			}
		}
		outMissing = true;
		return kNoTexture;
	}

	/// @brief モデル内部の八分木。エディタで編集中は毎フレーム設定し直すことがあるため、モデルごとに1回だけ読んで使い回す
	/// @note モデルデータは読み込み後に変わらないので、ModelData のポインタをキーにする(失敗したものも覚えておき、作り直しを繰り返さない)
	class VolumeCache {
	public:
		explicit VolumeCache(SHEngine::ModelManager* modelManager) : modelManager_(modelManager) {}

		const Particle::InnerModel::Volume* Get(const std::string& modelName) {
			if (!modelManager_ || modelName.empty()) {
				return nullptr;
			}
			const ModelData* modelData = modelManager_->GetModelData(modelName);
			if (!modelData) {
				return nullptr;
			}
			static std::map<const ModelData*, Particle::InnerModel::Volume> volumes;
			if (auto it = volumes.find(modelData); it != volumes.end()) {
				return it->second.cells.empty() ? nullptr : &it->second;
			}
			Particle::InnerModel::Volume& volume = volumes[modelData];
			if (!Particle::InnerModel::LoadInnerModelBuffer(modelData, volume)) {
				if (!Particle::InnerModel::CreateInnderModelBuffer(modelData) || !Particle::InnerModel::LoadInnerModelBuffer(modelData, volume)) {
					volume = {};
					return nullptr;
				}
			}
			return volume.cells.empty() ? nullptr : &volume;
		}

	private:
		SHEngine::ModelManager* modelManager_ = nullptr;
	};

}

bool Particle::PathEmit::SetupPathEmit(SHEngine::ComputeTrigger* trigger, SHEngine::BufferContainer* container,
	const BezierFrameLUT& lut, const PathProfile& profile,
	SHEngine::TextureManager* textureManager, SHEngine::ModelManager* modelManager,
	const Desc& desc, Info* info) {
	Info result;
	if (info) {
		*info = result;
	}
	if (!trigger || !container || lut.IsEmpty()) {
		return false;
	}

	const float length = lut.GetLength();

	// 使えるパーティクル数。"Particles" が無ければ必要な分だけ
	const auto& counts = trigger->GetArguments().counts;
	const auto particlesIt = counts.find("Particles");
	result.requiredCount = profile.GetParticleCount(length);
	result.capacity = particlesIt != counts.end() ? particlesIt->second : result.requiredCount;

	std::mt19937_64 rng(desc.seed != 0 ? desc.seed : std::random_device{}());

	std::vector<GPUPart> gpuParts;
	std::vector<Vector3> samples;
	uint32_t used = 0;

	// 残りの数に収まるように切り詰める
	auto takeCount = [&](uint32_t want) {
		const uint32_t remain = result.capacity - used;
		if (want > remain) {
			result.truncated = true;
			return remain;
		}
		return want;
		};

	// ---- 連続 ----
	for (const PathPart& part : profile.parts) {
		if (!part.enabled || part.type != PathPartType::kContinuous) {
			continue;
		}
		const uint32_t count = takeCount(part.GetParticleCount(length));
		if (count == 0) {
			continue;
		}

		GPUPart gpu{};
		gpu.particleOffset = used;
		gpu.particleCount = count;
		part.range.Resolve(length, gpu.begin, gpu.end);

		bool missing = false;
		gpu.textureIndex = FindMaskTexture(textureManager, part.mask.texture, missing);
		if (missing) {
			++result.skippedPartCount;
			GetPathEmitLogger()->warn("PathEmit: 部品 \"{}\" のマスク \"{}\" が読み込まれていないため、断面全体に配置します", part.name, part.mask.texture);
		}
		gpu.channel = std::min(part.mask.channel, 3u);
		gpu.threshold = part.mask.threshold;
		gpu.flags = (part.mask.invert ? kPartFlagInvert : 0u) | (part.mask.flipX ? kPartFlagFlipX : 0u) | (part.mask.flipY ? kPartFlagFlipY : 0u);

		gpu.offset = { part.transform.offset.x, part.transform.offset.y };
		gpu.size = { part.transform.scale.x, part.transform.scale.y };
		gpu.rotationCos = std::cos(part.transform.rotation.z * kDegToRad);
		gpu.rotationSin = std::sin(part.transform.rotation.z * kDegToRad);
		gpu.color = part.particle.color;

		gpuParts.push_back(gpu);
		used += count;
	}
	const uint32_t continuousPartCount = uint32_t(gpuParts.size());
	result.continuousCount = used;

	// ---- 周期 ----
	VolumeCache volumes(modelManager);
	for (const PathPart& part : profile.parts) {
		if (!part.enabled || part.type != PathPartType::kPeriodic || part.particle.perInstance == 0) {
			continue;
		}
		const uint32_t want = part.GetParticleCount(length);
		if (want == 0) {
			continue;
		}

		const Particle::InnerModel::Volume* volume = volumes.Get(part.model.model);
		if (!volume) {
			++result.skippedPartCount;
			GetPathEmitLogger()->warn("PathEmit: 部品 \"{}\" のモデル \"{}\" の内部を求められないため、配置しません", part.name, part.model.model);
			continue;
		}

		const uint32_t count = takeCount(want);
		if (count == 0) {
			continue;
		}

		GPUPart gpu{};
		gpu.particleOffset = used;
		gpu.particleCount = count;
		gpu.textureIndex = kNoTexture;
		gpu.flags = part.periodic.bend ? kPartFlagBend : 0u;
		gpu.begin = part.GetInstancePosition(0, length);
		gpu.interval = part.periodic.interval;
		gpu.sampleOffset = uint32_t(samples.size());
		gpu.samplesPerInstance = part.particle.perInstance;
		gpu.color = part.particle.color;

		// モデル内部の点を、ローカル調整(スケール → 回転 → 位置)まで済ませておく。各個体はこの並びを共有する
		const Matrix4x4 rotation = Matrix::MakeRotationMatrix(part.transform.rotation * kDegToRad);
		for (uint32_t i = 0; i < part.particle.perInstance; ++i) {
			Vector3 p = { 0.0f, 0.0f, 0.0f };
			Particle::InnerModel::SampleInnerModel(*volume, rng, p);
			samples.push_back((p * part.transform.scale) * rotation + part.transform.offset);
		}

		gpuParts.push_back(gpu);
		used += count;
	}
	const uint32_t periodicPartCount = uint32_t(gpuParts.size()) - continuousPartCount;
	result.periodicCount = used - result.continuousCount;

	if (result.truncated) {
		GetPathEmitLogger()->warn("PathEmit: パーティクルが足りません(必要 {} / 使える {})。後ろの部品を削りました", result.requiredCount, result.capacity);
	}

	// ---- GPUへ ----
	GPUConfig config{};
	config.frameCount = uint32_t(lut.GetFrames().size());
	config.closed = lut.IsClosed() ? 1u : 0u;
	config.pathLength = length;
	config.frameSpacing = lut.GetSpacing();
	config.seed = uint32_t(rng());
	config.maxAttempts = std::max(desc.maxAttempts, 1u);
	config.particleScale = desc.particleScale;
	config.continuousPartCount = continuousPartCount;
	config.continuousParticleCount = result.continuousCount;
	config.periodicPartCount = periodicPartCount;
	config.periodicParticleCount = result.periodicCount;

	// 空のバッファは作れないため最低1要素
	if (gpuParts.empty()) {
		gpuParts.push_back({});
	}
	if (samples.empty()) {
		samples.push_back({ 0.0f, 0.0f, 0.0f });
	}
	const std::vector<BezierFrame>& frames = lut.GetFrames();

	// 編集で大きさが変わりやすいので、作り直すときは2の累乗に切り上げる
	using EmitFunc::ReuseOrCreate;
	auto* configBuffer = ReuseOrCreate(trigger, container, BufferType::CBV, sizeof(GPUConfig), 1, "PathEmitConfig", "PathEmitConfig");
	auto* frameBuffer = ReuseOrCreate(trigger, container, BufferType::SRV, sizeof(BezierFrame), uint32_t(frames.size()), "PathFrames", "PathFrames", true);
	auto* partBuffer = ReuseOrCreate(trigger, container, BufferType::SRV, sizeof(GPUPart), uint32_t(gpuParts.size()), "PathParts", "PathParts", true);
	auto* sampleBuffer = ReuseOrCreate(trigger, container, BufferType::SRV, sizeof(Vector3), uint32_t(samples.size()), "PathSamples", "PathSamples", true);

	configBuffer->CopyBuffer(&config, sizeof(config));
	frameBuffer->CopyBuffer(frames.data(), sizeof(BezierFrame) * frames.size());
	partBuffer->CopyBuffer(gpuParts.data(), sizeof(GPUPart) * gpuParts.size());
	sampleBuffer->CopyBuffer(samples.data(), sizeof(Vector3) * samples.size());

	trigger->Bind("PathEmitConfig", configBuffer);
	trigger->Bind("PathFrames", frameBuffer);
	trigger->Bind("PathParts", partBuffer);
	trigger->Bind("PathSamples", sampleBuffer);

	// 連続は自分の分だけ、周期は残り全部(余りを隠すため)
	trigger->SetCount("PathContinuous", result.continuousCount);
	trigger->SetCount("PathPeriodic", result.capacity - result.continuousCount);

	// b0: パーティクル数, t0: indexList, u0~u3: position/rotation/scale/color は trigger に既定として割り当て済みのものを使う
	// 保存データ(ComputeGraphウィンドウで編集・保存したもの)がなければ既定のグラフを作る
	using SHEngine::SlotRequest;
	if (SHEngine::ComputeGraph* graph = trigger->GetGraph(); graph->HasNoDispatch()) {
		auto continuous = graph->AppendDispatch("Particle/EmitFunc/Path/Continuous.CS.hlsl", "PathContinuous");
		graph->ConnectArgument(continuous, SlotRequest::Type::CBV, 1, "PathEmitConfig");
		graph->ConnectArgument(continuous, SlotRequest::Type::SRV, 1, "PathFrames");
		graph->ConnectArgument(continuous, SlotRequest::Type::SRV, 2, "PathParts");

		auto periodic = graph->AppendDispatch("Particle/EmitFunc/Path/Periodic.CS.hlsl", "PathPeriodic");
		graph->ConnectArgument(periodic, SlotRequest::Type::CBV, 1, "PathEmitConfig");
		graph->ConnectArgument(periodic, SlotRequest::Type::SRV, 1, "PathFrames");
		graph->ConnectArgument(periodic, SlotRequest::Type::SRV, 2, "PathParts");
		graph->ConnectArgument(periodic, SlotRequest::Type::SRV, 3, "PathSamples");
	}

	if (info) {
		*info = result;
	}
	return true;
}
