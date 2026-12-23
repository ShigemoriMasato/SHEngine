#pragma once
#include <Particle/ParticleSystem.h>
#include <Particle/EmitFunc/PathEmit.h>
#include <Tool/BezierEditor/BezierEditor.h>
#include <Tool/PathProfileEditor/PathProfileEditor.h>
#include <Utility/Vector.h>
#include <string>
#include <MoveLimit/MoveLimitSystem.h>
#include <InteractArea/InteractAreaHandle.h>

class BinaryManager;

/// @brief スタート地点の壁。インタラクトで少しずつほぐれ、hitsToBreak 回で吹き飛んで道(PathEmit)の形へ集まる。
/// インタラクトされたかの判定と、壁に戻すきっかけは StartPoint が受け持つ
/// 調整値の保存・読み込みは StartPoint がファイルをまとめて行う (Compiled/Binary/StartPoint.bin)
class StartWall {
public:

	/// @brief Interact の結果 (カメラシェイクなどに使う)
	enum class Event {
		None,
		Hit,		// 壁にインタラクトした (まだ壊れていない)
		Broken,		// 完全に壊した
	};

	/// @brief 壁の状態 (BreakCommon.hlsli の kPhase* と同じ値)
	enum class Phase : uint32_t {
		Wall = 0,	// 壁 (インタラクトで少しずつほぐれる)
		Broken = 1,	// 完全に壊れて吹き飛んでいる
		Road = 2,	// 道の座標へ補完中
	};

	/// @brief 保存する進行状況
	struct State {
		bool isRoad = false;		// 道になっているか
		uint32_t hitCount = 0;		// 叩いた回数。道になっていれば使わない
	};

	/// @param container 処理で使う GPUBuffer の作成先 (StartPoint のコンテナ)
	/// @param area 壁の前のエリア (非所有)。Initialize より前に登録しておくこと
	StartWall(ParticleSystem* cubeParticle, ICC* icc, BezierEditor* bezierEditor, PathProfileEditor* pathProfileEditor,
		SHEngine::BufferContainer* container, MoveLimitSystem* moveLimit, InteractAreaHandle* area);

	void Initialize(SHEngine::TextureManager* textureManager, SHEngine::ModelManager* modelManager);

	/// @brief インタラクト 1 回分の処理。壁のとき以外は何もしない
	/// @param playerPosition プレイヤーのワールド座標
	Event Interact(const Vector3& playerPosition);
	/// @brief 演出を進める。Interact / ResetWall より後に呼ぶ
	void Update(float deltaTime);

	/// @brief 壁を元に戻す
	void ResetWall();

	/// @brief 今の進行状況を、保存する形にする
	State GetState() const;
	/// @brief 進行状況を反映する。演出は見せず、最初からその状態だったように置く
	void RestoreState(const State& state);

	Phase GetPhase() const { return phase_; }
	/// @brief 道になっているか (壊れた後、道へ補完し始めた)
	bool IsRoad() const { return phase_ == Phase::Road; }

	/// @brief 調整値を書き込む / 読み込む。読み込みに失敗した場合は今の値を維持する
	void SaveData(BinaryManager& file) const;
	bool LoadData(BinaryManager& file);

	void DrawImGui();

private:

	/// @brief data_.emitterPosition をエミッターの parentMatrix に反映する
	void ApplyParentMatrix();

	/// @brief PathEmitのデータを挿入する
	void SetupPathEmit(SHEngine::TextureManager* textureManager, SHEngine::ModelManager* modelManager);

	/// @brief 壁を壊す演出のグラフを (保存データが無ければ) コードで組み立て、引数をBindする
	void SetupBreakGraphs();

	/// @brief 壁の半分の大きさ (エミッターのローカル, x:幅 y:高さ)
	Vector2 GetWallHalfSize() const;

	/// @brief 演出の状態を GPU へ送る
	void UploadBreakState(float deltaTime);

	struct HitConfig {
		Vector3 hitPosition;
		float colorRadius = 10.0f;

		float stressRatio = 0.5f;      // stressを与えられる割合
		float stressRadius = 100.0f;     // stressを与えない範囲(ワールド単位)
		float stressMax = 3.0f;        // stressの最大の強さ
	};

	/// @brief 壁を壊す演出の調整値
	struct BreakConfig {
		uint32_t hitsToBreak = 3;		// 完全に壊れるまでのインタラクト回数
		float brokenDuration = 1.5f;	// 壊れてから道へ補完し始めるまで[秒]

		float shockRadius = 6.0f;		// 衝撃が届く半径
		float shockStrength = 1.5f;		// 衝撃で押し出す強さ
		float loosenDepth = 0.15f;		// 1回でほぐれる深さ (縁から中心までを1とした割合)
		float loosenSpeed = 1.5f;		// ほぐれた粒の初速
		float explodeStrength = 30.0f;	// 完全に壊れたときの初速

		float springSharpness = 8.0f;	// 固定された粒が戻る速さ
		float looseDrag = 1.5f;			// ほぐれた粒の減速
		float brokenDrag = 2.0f;		// 吹き飛んだ粒の減速
		float roadSharpness = 4.0f;		// 道へ補完する速さ
		float roadStagger = 1.0f;		// 粒ごとの補完開始のばらつき[秒]
		float roadBlendTime = 0.6f;		// 補完の強さが最大になるまで[秒]
	};

	/// @brief BreakCommon.hlsli の BreakState と同じ並び
	struct BreakGPUState {
		Vector3 hitPosition;
		float deltaTime = 0.0f;

		uint32_t phase = 0;
		uint32_t hitCount = 0;
		float phaseTime = 0.0f;
		float particleScale = 0.0f;

		uint32_t wallSize[2] = {};
		float time = 0.0f;
		float shockRadius = 0.0f;

		float shockStrength = 0.0f;
		float loosenDepth = 0.0f;
		float loosenSpeed = 0.0f;
		float explodeStrength = 0.0f;

		float springSharpness = 0.0f;
		float looseDrag = 0.0f;
		float brokenDrag = 0.0f;
		float roadSharpness = 0.0f;

		float roadStagger = 0.0f;
		float roadBlendTime = 0.0f;
		float rippleTime = 0.0f;
		float padding = 0.0f;
	};
	static_assert(sizeof(BreakGPUState) == 96, "BreakCommon.hlsli の BreakState と合わせる");

	/// @brief 壁の調整値。実行中状態(エミッター・LUT等)は含めない
	struct Data {
		// v2: breakConfig を追加 (v1 も読める)
		// v3: breakConfig.interactRange を削除 (判定は InteractArea で行う)
		static constexpr uint32_t kVersion = 3;

		uint32_t wallSize[2] = { 1024, 256 };
		Vector4 wallColor = { 0.5f, 0.5f, 0.5f, 1.0f };

		// ---- エミッター ----
		Vector3 emitterPosition = { 0.0f, 0.0f, 0.0f };	// parentMatrix の平行移動成分
		HitConfig hitConfig; // プレイヤーが当たったときの stress の強さなど

		// ---- ベジエの道 ----
		Particle::PathEmit::Desc pathDesc;

		// ---- 壁を壊す演出 ----
		BreakConfig breakConfig;

		void Save(BinaryManager& manager) const;
		bool Load(BinaryManager& manager);
		void Validate();
	};

	static constexpr uint32_t kParticleCount = 1024 * 256;

	MoveLimitSystem* moveLimit_;
	InteractAreaHandle* area_;

	const std::string bezierName_ = "StartPoint";
	const std::string pathProfileName_ = "StartPoint";
	Data data_;

#ifndef SH_RELEASE
	SHEngine::TextureManager* textureManager_ = nullptr;
	SHEngine::ModelManager* modelManager_ = nullptr;

	uint32_t pathRevision_ = 0;
	uint32_t profileRevision_ = 0;
#endif
	Particle::PathEmit::Info pathDebugInfo_;

	// ---- Buffer ----
	SHEngine::GPUBuffer* wallSizeBuffer_ = nullptr;
	SHEngine::GPUBuffer* hitConfigBuffer_ = nullptr;
	SHEngine::GPUBuffer* wallColorBuffer_ = nullptr;
	SHEngine::GPUBuffer* breakStateBuffer_ = nullptr;
	SHEngine::GPUBuffer* roadPositionBuffer_ = nullptr;
	SHEngine::GPUBuffer* roadRotationBuffer_ = nullptr;
	SHEngine::GPUBuffer* roadColorBuffer_ = nullptr;
	SHEngine::GPUBuffer* addColorBuffer_ = nullptr;
	SHEngine::GPUBuffer* wallVelocityBuffer_ = nullptr;
	SHEngine::GPUBuffer* wallLooseBuffer_ = nullptr;

	// ---- Particle ----
	SHEngine::BufferContainer* container_ = nullptr;
	Particle::Emitter* emitter_ = nullptr;

	SHEngine::ComputeTrigger* initializeTrigger_ = nullptr;
	SHEngine::ComputeTrigger* wallUpdate_ = nullptr;
	SHEngine::ComputeTrigger* brokenTrigger_ = nullptr;
	SHEngine::ComputeTrigger* breakResetTrigger_ = nullptr;
	SHEngine::ComputeTrigger* breakInteractTrigger_ = nullptr;
	SHEngine::ComputeTrigger* breakUpdateTrigger_ = nullptr;

	// ---- 壁を壊す演出 (実行中状態, 保存しない) ----
	Phase phase_ = Phase::Wall;
	uint32_t hitCount_ = 0;
	float phaseTime_ = 0.0f;
	float time_ = 0.0f;
	static constexpr float kNoRipple = 1000.0f;	// 波が壁の外へ抜けきっている秒数
	float rippleTime_ = kNoRipple;	// 最後に叩いて波が立ってからの秒数
	Vector3 lastHitPosition_ = {};	// エミッターのローカル
	bool snapToRoad_ = false;		// 次の更新で、補完せずに道の座標へ置く (セーブの復元用)

	// ---- エディタ ----
	BezierEditor* bezierEditor_ = nullptr;
	PathProfileEditor* pathProfileEditor_ = nullptr;

};
