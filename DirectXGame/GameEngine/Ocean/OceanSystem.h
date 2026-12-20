#pragma once
#include <Camera/Camera.h>
#include <Compute/ComputeObject.h>
#include <Render/Buffer/BufferContainer.h>
#include <Render/MeshRenderer.h>
#include <Utility/Vector.h>
#include <array>
#include <cstdint>
#include <memory>
#include <string>

/// @brief 粒でできた海。カプセルの物体を動かすと、水面が盛り上がり、波紋が広がり、飛沫が上がる。
///   海面 : XZ平面の格子で波を計算し (高さと上下の速さ)、その上に粒を並べる
///   飛沫 : 物体が水面を横切った所と、水から出た体の表面から粒を出す。重力で落ち、水面を叩いて波紋を作る
/// 格子は1マスに高さを1つしか持てず、砕けて飛ぶ水は表せないので、そこだけを飛沫の粒に任せている。
///
/// 使い方:
///   ocean.SetBody(0, { 頭の位置, 尾の位置, 半径 });	// 毎フレーム。速度は前のフレームとの差から求める
///   ocean.SetVisible(true);							// 中心から広がって現れる
///   ocean.Update(deltaTime, icc);
///   ocean.Draw(dcc);
///
/// @note 粒は不透明の丸で描き、深度を書く。他の物体との前後関係は描画順によらず正しくなる
class OceanSystem {
public:

	/// @brief 水を動かす物体の最大数 (OceanCommon.hlsli の OCEAN_MAX_BODIES と合わせる)
	static constexpr uint32_t kMaxBodies = 16;

	/// @brief 水を動かすカプセル (ワールド)
	struct Body {
		Vector3 start;
		Vector3 end;
		float radius = 1.0f;
	};

	/// @brief 作るときに決める設定
	struct BuildConfig {
		uint32_t gridSize = 256;				// 波の格子の1辺のマス数
		uint32_t surfaceCount = 1024 * 384;		// 海面の粒の数
		uint32_t sprayCount = 1024 * 1024;		// 同時に飛んでいられる飛沫の数
	};

	/// @brief 調整値。実行中にいつ変えてもよい
	struct Config {
		// ---- 配置 ----
		Vector3 center = { 0.0f, 0.0f, 0.0f };	// y は静かなときの水面の高さ
		float areaRadius = 48.0f;
		float edgeFade = 8.0f;			// 縁で粒が小さくなっていく幅
		float expandSpeed = 25.0f;		// 現れる速さ [m/s]
		float shrinkSpeed = 35.0f;		// 消える速さ [m/s]

		// ---- 波 ----
		float waveSpeed = 8.0f;			// 波紋が広がる速さ [m/s]
		float waveDamping = 0.5f;		// 波の減衰 [1/s]
		float waveRestore = 0.6f;		// 静かな高さへ戻ろうとする強さ
		float swellHeight = 0.6f;		// 何もしなくても揺れているうねり
		float swellLength = 22.0f;
		float swellSpeed = 1.1f;
		float currentX = 0.6f;			// 海流 [m/s]
		float currentZ = 0.25f;

		// ---- 物体 → 海面 ----
		float bodyPush = 12.0f;			// 水面が物体の動きに追いつく速さ [1/s]
		float bodyPushRange = 2.5f;		// 物体の表面からこの距離まで水を動かす
		float maxWaveHeight = 3.0f;		// これより高く持ち上がった水面はちぎれる
		float foamGain = 0.5f;
		float foamDecay = 0.6f;

		// ---- 海面の粒 ----
		float surfaceSize = 0.13f;
		float surfaceSpring = 1.2f;
		float surfaceDamping = 1.0f;
		float surfaceDrag = 5.0f;		// 物体に引きずられる強さ
		float surfaceSlope = 6.0f;		// 波の坂を滑る強さ
		float surfaceTurbulence = 1.2f;
		float surfaceStretch = 0.06f;	// 何秒分の移動を長さにするか

		// ---- 飛沫 ----
		float spraySize = 0.10f;
		float sprayLife = 4.5f;
		float sprayStretch = 0.045f;
		float gravity = 12.0f;
		float sprayDrag = 0.35f;
		float sprayTurbulence = 3.0f;
		float turbulenceScale = 0.35f;	// 渦の細かさ
		float sprayFriction = 4.0f;		// 物体に触れた水が引きずられる強さ
		float impactStrength = 0.002f;	// 落ちた飛沫が水面を叩く強さ

		// ---- 飛沫の出し方 ----
		float splashRate = 500.0f;		// 横切る長さ1m・速さ1m/sあたりの、1秒に出す粒の数
		float splashMinSpeed = 1.5f;	// これより遅いとしぶきは出ない
		float splashUp = 0.9f;			// 以下4つは、物体の速さに対する倍率
		float splashOut = 0.45f;
		float splashCarry = 0.55f;
		float splashRandom = 0.2f;
		float dripRate = 1500.0f;		// 水から出た長さ1mあたりの、1秒に流れ落ちる粒の数
		float dripTime = 1.8f;			// 水から出た後、流れ落ち続ける時間 [s]

		// ---- 色 ----
		Vector3 deepColor = { 0.01f, 0.05f, 0.16f };
		Vector3 crestColor = { 0.08f, 0.38f, 0.62f };
		Vector3 foamColor = { 0.75f, 0.90f, 1.0f };
	};

	/// @param parent バッファ一覧上の親 (所有しない)
	/// @param profileName GpuProfiler での区間の名前
	OceanSystem(SHEngine::BufferContainer* parent, const BuildConfig& buildConfig, const std::string& profileName = "Ocean");

	OceanSystem(const OceanSystem&) = delete;
	OceanSystem& operator=(const OceanSystem&) = delete;

	/// @brief 次の Update で、波と飛沫を消して静かな海に戻す
	void Reset();

	/// @brief 物体を置く / 動かす。動かし続ける間は毎フレーム呼ぶ
	/// @param index 物体の番号 (0 ~ kMaxBodies - 1)。同じ物体には同じ番号を使うこと (速度を前のフレームとの差から求めるため)
	void SetBody(uint32_t index, const Body& body);
	/// @brief 物体をなくす
	void RemoveBody(uint32_t index);

	/// @brief 海を出すか。中心から広がって現れ、縁から消える
	void SetVisible(bool visible) { visible_ = visible; }

	/// @brief 波と粒の計算を Compute へ積む。何も見えていない間は何もしない
	void Update(float deltaTime, ICC* icc);
	void Draw(DCC* dcc);

	void SetCamera(const Camera* camera) { camera_ = camera; }

	Config& GetConfig() { return config_; }
	const Config& GetConfig() const { return config_; }
	void SetConfig(const Config& config) { config_ = config; }

	bool IsActive() const { return active_; }
	/// @brief 前の Update で出した飛沫の数
	uint32_t GetEmitCount() const { return gpuConfig_.emitCount; }

private:

	/// @brief OceanCommon.hlsli の OceanConfig と同じ並び
	struct GPUConfig {
		uint32_t gridSize;
		float cellSize;
		float deltaTime;
		float time;

		Vector2 center;
		float waterLevel;
		float waveSpeed;

		float waveDamping;
		float waveRestore;
		float swellHeight;
		float swellLength;

		float swellSpeed;
		float revealRadius;
		float areaRadius;
		float edgeFade;

		float bodyPush;
		float bodyPushRange;
		float maxWaveHeight;
		float foamGain;

		float foamDecay;
		uint32_t surfaceCount;
		float surfaceSize;
		float surfaceSpring;

		float surfaceDamping;
		float surfaceDrag;
		float surfaceSlope;
		float surfaceTurbulence;

		Vector3 deepColor;
		float spraySize;

		Vector3 crestColor;
		float sprayLife;

		Vector3 foamColor;
		float gravity;

		float sprayDrag;
		float sprayTurbulence;
		float turbulenceScale;
		float sprayFriction;

		uint32_t sprayCount;
		uint32_t emitOffset;
		uint32_t emitCount;
		uint32_t seed;

		float splashUp;
		float splashOut;
		float splashCarry;
		float splashRandom;

		Vector2 currentOffset;
		float impactStrength;
		uint32_t bodyCount;
	};
	static_assert(sizeof(GPUConfig) == 224, "OceanCommon.hlsli の OceanConfig と合わせる");

	/// @brief OceanCommon.hlsli の OceanBody と同じ並び
	struct GPUBody {
		Vector3 start;
		float radius = 0.0f;
		Vector3 end;
		uint32_t splashCount = 0;
		Vector3 startVelocity;
		uint32_t dripCount = 0;
		Vector3 endVelocity;
		float padding = 0.0f;
	};
	static_assert(sizeof(GPUBody) == 64, "OceanCommon.hlsli の OceanBody と合わせる");

	struct CameraData {
		Matrix4x4 vpMatrix;
		Matrix4x4 billboardMatrix;
	};

	/// @brief Ocean.MS.hlsl の DrawConfig と同じ並び
	struct DrawConfig {
		uint32_t particleCount = 0;
		float stretch = 0.0f;
		float maxStretch = 0.0f;
		float padding = 0.0f;
	};

	struct BodyState {
		Body current;
		Body previous;
		bool enabled = false;
		bool hasPrevious = false;
		float wetness = 0.0f;		// 1: 濡れたばかり, 0: 乾いた
		float splashRemainder = 0.0f;	// 1粒に満たない分を次のフレームへ持ち越す
		float dripRemainder = 0.0f;
	};

	std::unique_ptr<SHEngine::ComputeObject> CreateCompute(const std::string& shader, uint32_t count, bool useBodies);
	void CreateBuffers();
	void CreatePasses();
	void CreateRenderer(std::unique_ptr<SHEngine::MeshRenderer>& renderer, SHEngine::GPUBuffer* drawConfig,
		SHEngine::GPUBuffer* positions, SHEngine::GPUBuffer* velocities, SHEngine::GPUBuffer* colors, uint32_t count);

	/// @brief 物体の速度と、出す飛沫の数を決めて gpuBodies_ に詰める
	void UpdateBodies(float deltaTime);
	void UploadConfig(float deltaTime);

	const BuildConfig buildConfig_;
	const std::string profileName_;
	Config config_;

	// ---- バッファ ----
	SHEngine::BufferContainer* container_ = nullptr;
	SHEngine::GPUBuffer* configBuffer_ = nullptr;
	SHEngine::GPUBuffer* bodyBuffer_ = nullptr;
	SHEngine::GPUBuffer* cameraBuffer_ = nullptr;
	SHEngine::GPUBuffer* surfaceDrawBuffer_ = nullptr;
	SHEngine::GPUBuffer* sprayDrawBuffer_ = nullptr;

	SHEngine::GPUBuffer* stateA_ = nullptr;		// float3 * マス数 (高さ, 上下の速さ, 泡)。フレームの始めと終わり
	SHEngine::GPUBuffer* stateB_ = nullptr;		// 途中
	SHEngine::GPUBuffer* impulses_ = nullptr;	// int * マス数。落ちた飛沫が水面を叩いた強さ

	SHEngine::GPUBuffer* surfaceMotions_ = nullptr;		// float4 * 海面の粒の数
	SHEngine::GPUBuffer* surfacePositions_ = nullptr;
	SHEngine::GPUBuffer* surfaceVelocities_ = nullptr;
	SHEngine::GPUBuffer* surfaceColors_ = nullptr;

	SHEngine::GPUBuffer* sprayPositions_ = nullptr;		// float4 * 飛沫の数
	SHEngine::GPUBuffer* sprayVelocities_ = nullptr;
	SHEngine::GPUBuffer* sprayColors_ = nullptr;

	// ---- 計算 ----
	std::unique_ptr<SHEngine::ComputeObject> clearGrid_;
	std::unique_ptr<SHEngine::ComputeObject> clearParticles_;
	std::unique_ptr<SHEngine::ComputeObject> addForce_;
	std::unique_ptr<SHEngine::ComputeObject> waveAtoB_;
	std::unique_ptr<SHEngine::ComputeObject> waveBtoA_;
	std::unique_ptr<SHEngine::ComputeObject> updateSurface_;
	std::unique_ptr<SHEngine::ComputeObject> emitSpray_;
	std::unique_ptr<SHEngine::ComputeObject> updateSpray_;

	// ---- 描画 ----
	const Camera* camera_ = nullptr;
	std::unique_ptr<SHEngine::MeshRenderer> surfaceRenderer_;
	std::unique_ptr<SHEngine::MeshRenderer> sprayRenderer_;

	// ---- 実行中状態 ----
	std::array<BodyState, kMaxBodies> bodies_{};
	std::array<GPUBody, kMaxBodies> gpuBodies_{};
	GPUConfig gpuConfig_{};
	float time_ = 0.0f;
	Vector2 currentOffset_ = { 0.0f, 0.0f };
	float revealRadius_ = 0.0f;
	float sprayTimer_ = 0.0f;	// 最後に飛沫を出してから、全て消えるまでの残り時間
	uint32_t emitOffset_ = 0;
	uint32_t frame_ = 0;
	bool visible_ = false;
	bool active_ = false;		// 計算・描画するものがあるか
	bool needsClear_ = true;
};
