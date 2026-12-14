#pragma once
#include <Compute/Graph/ComputeTrigger.h>
#include <Render/Buffer/BufferContainer.h>
#include <Render/MeshRenderer.h>
#include <Camera/Camera.h>
#include <Utility/Vector.h>
#include <cstdint>
#include <memory>

/// @brief 霧専用のパーティクルシステム。XZ平面の2D流体(風向きマップ)で粒を流し、ばねで元の位置へ戻す。
///   流体 : 移流 → 外力(プレイヤー) → 渦度強調 → 発散 → 圧力(ヤコビ法, ピンポン) → 圧力の坂を引く
///   粒   : 風に乗る(平面からの高さの差で弱まる) + 元の位置へのばね + プレイヤーの球から押し出す
/// 流体のグリッドはプレイヤーについて回り(1マス単位)、プレイヤーの周りだけを解く。粒はワールドに固定された範囲に置く。
/// 流体の平面の高さ(planeY)はプレイヤーのyに遅れて追従する。
/// 処理の並びは ComputeGraph "Fog/Update" に保存され、ノード画面で差し替えられる(保存がなければコードの既定を組む)
class FogSystem {
public:

	/// @brief 作り直しが必要な設定 (変えたら Rebuild)
	struct BuildConfig {
		// 流体のグリッドはプレイヤーを中心について回る (1マス単位でずれる)
		uint32_t gridWidth = 64;		// 流体のマス数 (X)
		uint32_t gridHeight = 64;		// 流体のマス数 (Z)
		float cellSize = 1.0f;			// 1マスの大きさ(ワールド単位)

		// 粒(霧)を置く範囲。グリッドとは別で、ワールドに固定される
		Vector2 fogCenter = { 0.0f, 0.0f };		// ワールドXZ
		Vector2 fogSize = { 64.0f, 64.0f };		// ワールド単位
		uint32_t particleCount = 64 * 64 * 8;
		float fogBottomY = -1.5f;		// 粒を置く高さの範囲
		float fogTopY = 1.5f;
		uint32_t seed = 1;				// 粒の配置の乱数
	};

	/// @brief 毎フレーム反映される設定
	struct Config {
		// ---- 流体 ----
		uint32_t pressureIterations = 30;	// 圧力のヤコビ法の回数 (奇数に切り上げる)
		float velocityDissipation = 1.5f;	// 風の減衰(1/秒)
		float vorticity = 8.0f;				// 渦度強調の強さ
		float forceRadius = 1.5f;			// プレイヤーが風を起こす範囲(ワールド単位)
		float forceStrength = 12.0f;		// プレイヤーの速度に風が追従する速さ(1/秒)

		// ---- 平面 ----
		float planeFollowRate = 4.0f;		// planeY がプレイヤーのyに追従する速さ(1/秒)
		float thickness = 1.5f;				// 平面から離れると風が効かなくなる距離(ワールド単位)

		// ---- 粒 ----
		float windInfluence = 1.0f;			// 風に乗る強さ
		float windFollowRate = 6.0f;		// 粒の速度が風に追従する速さ(1/秒)
		float springStiffness = 2.0f;		// 元の位置へ戻るばね(1/秒²)
		float particleDamping = 1.5f;		// 粒の速度の減衰(1/秒)
		float pushRadiusScale = 1.3f;		// プレイヤーの半径の何倍まで粒を押し出すか
		float particleSize = 0.12f;
		Vector4 color = { 0.85f, 0.88f, 0.95f, 0.35f };

		// ---- 散り方 (すべて0にすると、粒は風にそのまま乗る印になる) ----
		float particleVariation = 0.5f;		// 粒ごとの、風への乗りやすさ・減衰のばらつき (0～1)
		float turbulence = 1.5f;			// 細かい乱れの強さ。その場所の風の強さに比例する
		float turbulenceScale = 0.8f;		// 乱れの細かさ (1ワールド単位あたりの模様の数)
		float turbulenceSpeed = 0.6f;		// 乱れの模様が変わる速さ
		float verticalScatter = 0.6f;		// 乱れのうち上下に散らす割合
	};

	/// @param parent バッファ一覧上の親 (所有しない)
	explicit FogSystem(SHEngine::BufferContainer* parent);
	~FogSystem();

	FogSystem(const FogSystem&) = delete;
	FogSystem& operator=(const FogSystem&) = delete;

	/// @brief バッファを作り、流体と粒を初期状態にする
	void Initialize(const BuildConfig& buildConfig, ICC* icc);
	/// @brief BuildConfig を変えて作り直す
	void Rebuild(ICC* icc) { Initialize(buildConfig_, icc); }

	/// @param playerPosition 風を起こす球の中心
	/// @param playerVelocity 球の速度(ワールド単位/秒)
	/// @param playerRadius 球の半径
	void Update(float deltaTime, const Vector3& playerPosition, const Vector3& playerVelocity, float playerRadius, ICC* icc);
	void Draw(DCC* dcc);

	void SetCamera(const Camera* camera) { camera_ = camera; }
	void SetBlendMode(SHEngine::PSO::BlendStateID blendMode);

	Config& GetConfig() { return config_; }
	BuildConfig& GetBuildConfig() { return buildConfig_; }
	float GetPlaneY() const { return planeY_; }

	/// @brief 調整用のImGui。「作り直す」は次の Update で行う
	void DrawImGui();

private:

	/// @brief FogCommon.hlsli の FogConfig と同じ並び
	struct GPUConfig {
		uint32_t gridWidth;
		uint32_t gridHeight;
		float cellSize;
		float deltaTime;

		Vector2 gridOrigin;		// マス(0,0)の角のワールドXZ
		float planeY;
		float thickness;

		Vector3 playerPosition;
		float playerRadius;

		Vector3 playerVelocity;
		float forceRadius;

		float forceStrength;
		float velocityDissipation;
		float vorticity;
		float springStiffness;

		float particleDamping;
		float windInfluence;
		float windFollowRate;
		float pushRadiusScale;

		Vector4 color;

		uint32_t particleCount;
		float particleSize;
		float fogBottomY;
		float fogTopY;

		uint32_t seed;
		float time;				// 乱れの模様を動かす時間
		float particleVariation;
		float turbulence;

		float turbulenceScale;
		float turbulenceSpeed;
		float verticalScatter;
		float padding;

		int32_t gridShiftX;		// 前フレームからグリッドがずれたマス数。移流・圧力の読み出しで使う
		int32_t gridShiftZ;
		Vector2 fogAreaOrigin;	// 粒を置く範囲の角 (ワールドXZ)

		Vector2 fogAreaSize;
		float padding2[2];
	};
	static_assert(sizeof(GPUConfig) == 192, "FogCommon.hlsli の FogConfig と合わせる");

	struct CameraData {
		Matrix4x4 vpMatrix;
		Matrix4x4 billboardMatrix;
	};

	/// @brief グリッド・粒のバッファ。Rebuildで作り直す
	struct Buffers {
		SHEngine::GPUBuffer* velocityA = nullptr;		// float2 * マス数。フレームの始めと終わりの風
		SHEngine::GPUBuffer* velocityB = nullptr;		// float2 * マス数。途中の風
		SHEngine::GPUBuffer* pressureA = nullptr;		// float * マス数。前フレームの値から始める
		SHEngine::GPUBuffer* pressureB = nullptr;
		SHEngine::GPUBuffer* divergence = nullptr;		// float * マス数
		SHEngine::GPUBuffer* curl = nullptr;			// float * マス数
		SHEngine::GPUBuffer* positions = nullptr;		// float3 * 粒数
		SHEngine::GPUBuffer* basePositions = nullptr;	// float3 * 粒数。ばねの戻り先
		SHEngine::GPUBuffer* velocities = nullptr;		// float3 * 粒数
		SHEngine::GPUBuffer* colors = nullptr;			// float4 * 粒数
	};

	void CreateBuffers();
	/// @brief ComputeTriggerに引数を渡し、保存されたグラフがなければ既定の処理を組む
	void SetupGraph();
	void UploadConfig(float deltaTime, const Vector3& playerPosition, const Vector3& playerVelocity, float playerRadius);
	/// @brief グリッドの角をプレイヤーに合わせて動かし、ずれたマス数を gridShift_ に入れる
	void FollowPlayer(const Vector3& playerPosition);
	uint32_t GetCellCount() const { return buildConfig_.gridWidth * buildConfig_.gridHeight; }

	SHEngine::BufferContainer* container_ = nullptr;		// 自分のグループ
	SHEngine::BufferContainer* bufferGroup_ = nullptr;		// Rebuildで作り直すバッファのグループ
	SHEngine::GPUBuffer* configBuffer_ = nullptr;		// 毎フレームの設定
	SHEngine::GPUBuffer* initConfigBuffer_ = nullptr;	// 初期化用 (同じフレームの毎フレームの設定と分ける)
	SHEngine::GPUBuffer* cameraBuffer_ = nullptr;
	Buffers buffers_;

	BuildConfig buildConfig_;
	Config config_;
	GPUConfig gpuConfig_{};
	float planeY_ = 0.0f;
	bool planeInitialized_ = false;
	// グリッドの角 (マス単位の整数。ワールド = gridCell_ * cellSize)
	int32_t gridCellX_ = 0;
	int32_t gridCellZ_ = 0;
	int32_t gridShiftX_ = 0;
	int32_t gridShiftZ_ = 0;
	bool gridInitialized_ = false;
	float time_ = 0.0f;
	bool rebuildRequested_ = false;

	std::unique_ptr<SHEngine::ComputeTrigger> updateTrigger_;
	std::unique_ptr<SHEngine::ComputeObject> clearGrid_;
	std::unique_ptr<SHEngine::ComputeObject> initializeParticles_;

	const Camera* camera_ = nullptr;
	std::unique_ptr<SHEngine::MeshRenderer> renderer_;
};
