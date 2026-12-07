#pragma once
#include <InteractArea/InteractAreaSystem.h>
#include <Particle/ParticleSystem.h>
#include <Utility/Vector.h>
#include <cstdint>
#include <vector>

/// @brief InteractAreaSystem の見た目。エリアごとの光の柱と、プレイヤーから一番近いエリアへ伸びる誘導線を粒で描く。
///   遠い       : 上が開いた柱がゆっくり回る
///   線が届く   : 柱がねじれて速く回り、プレイヤーから誘導線が伸びる
///   面を通る   : 細い糸の暖簾が浮かび上がり、プレイヤーに押しのけられる
///   中にいる   : ねじれがほどけて頭上で閉じ、下から上へ白くなる
///   押した     : 回転が一瞬だけ跳ね上がる
///   初期化待ち : 動きは同じで、専用の色になる
/// ここでは「今どの状態か」をなめらかに変化する数値にするだけで、粒の位置は毎フレームシェーダーが求める
/// @note ParticleSystem より先に破棄すること (デストラクタでエミッターを解放する)
class InteractAreaRenderer {
public:

	/// @param particleSystem エミッターの作成先 (非所有, 立方体のもの)
	explicit InteractAreaRenderer(ParticleSystem* particleSystem);
	~InteractAreaRenderer();

	InteractAreaRenderer(const InteractAreaRenderer&) = delete;
	InteractAreaRenderer& operator=(const InteractAreaRenderer&) = delete;

	/// @brief 登録済みのエリアの柱を用意し、見た目を最初の状態に戻す。エリアを全て登録した後に呼ぶ
	void Initialize(const InteractAreaSystem& system, ICC* icc);

	/// @brief InteractAreaSystem::Update より後、ParticleSystem::Update より前に呼ぶ
	/// @param targetPosition 誘導線の始点 (プレイヤーの位置)
	void Update(float deltaTime, const InteractAreaSystem& system, const Vector3& targetPosition);

private:

	/// @brief PillarCommon.hlsli の PillarConfig と同じ並び
	struct PillarGPUConfig {
		float radius;
		float height;
		float spin;
		float twist;

		float flare;
		float closing;
		float white;
		float pulse;

		Vector3 targetPosition;
		float deltaTime;

		Vector4 outsideColor;
		Vector4 insideColor;
		Vector4 nearColor;

		uint32_t resetPart;
		float padding[3];
	};
	static_assert(sizeof(PillarGPUConfig) == 112, "PillarCommon.hlsli の PillarConfig と合わせる");

	/// @brief PillarCommon.hlsli の PartState と同じ並び。粒ごとの、プレイヤーに押しのけられる動き
	struct PartState {
		Vector3 offset;
		Vector3 velocity;
	};
	static_assert(sizeof(PartState) == 24, "PillarCommon.hlsli の PartState と合わせる");

	/// @brief Guide.CS.hlsl の GuideConfig と同じ並び
	struct GuideGPUConfig {
		Vector3 start;
		float alpha;

		Vector3 end;
		float phase;

		Vector4 color;

		float spacing;
		float padding[3];
	};
	static_assert(sizeof(GuideGPUConfig) == 64, "Guide.CS.hlsl の GuideConfig と合わせる");

	/// @brief 柱1本の状態
	struct PillarState {
		float spin = 0.0f;			// 柱全体の回転角。速さが変わっても飛ばないよう、角度を足していく
		float spinSpeed = 0.0f;
		float twist = 0.0f;			// 下端から上端までのねじれ角
		float twistVelocity = 0.0f;
		float flare = 0.0f;			// 上の開き具合
		float closing = 0.0f;		// 頭上の閉じ具合 (0～1)
		float white = 0.0f;			// 白くなった割合 (0～1)
		float wait = 0.0f;			// 初期化待ちの色になった割合 (0～1)
	};

	struct Pillar {
		// ParticleSystem が所有する。デストラクタで解放を依頼する
		Particle::Emitter* emitter = nullptr;
		Particle::Emitter* curtainEmitter = nullptr;	// 柱を囲む細い糸
		// emitter のコンテナが所有する。柱と糸の両方で使う
		SHEngine::GPUBuffer* configBuffer = nullptr;
		PillarState state;
		bool resetPart = true;	// 次の更新で、押しのけの動きを初期化する
	};

	/// @param usePartStates 粒ごとの押しのけの動きのバッファ (u4) を作ってつなぐか
	static void SetupGraph(Particle::Emitter* emitter, const char* shaderName, const char* configName, SHEngine::GPUBuffer* configBuffer, bool usePartStates);

	/// @param waiting 初期化待ちか。色だけに使う
	static void UpdatePillarState(PillarState& state, float deltaTime, bool waiting, bool linked, bool inside, bool interacted);
	/// @brief 状態の移り変わりを混ぜた色
	static InteractAreaSystem::ColorPreset GetColors(const InteractAreaSystem::Config& config, const PillarState& state);
	void UploadPillar(Pillar& pillar, float deltaTime, const CylinderShape& shape, const InteractAreaSystem::Config& config, const Vector3& targetPosition) const;
	/// @param desired 線をつなぎたいエリアの番号。無ければ -1
	void UpdateGuide(float deltaTime, const InteractAreaSystem& system, const Vector3& targetPosition, int desired);

	ParticleSystem* particleSystem_ = nullptr;

	std::vector<Pillar> pillars_;	// InteractAreaSystem::GetAreas() と同じ並び
	float pulse_ = 0.0f;			// 柱を昇る光の高さ (0: 下端 / 1: 上端。1 より上は次までの休み)

	// ================- 誘導線 -================
	Particle::Emitter* guideEmitter_ = nullptr;
	SHEngine::GPUBuffer* guideConfigBuffer_ = nullptr;
	int guideIndex_ = -1;		// 今つながっているエリアの番号
	float guideAlpha_ = 0.0f;
	float guidePhase_ = 0.0f;	// らせんの回転角
};
