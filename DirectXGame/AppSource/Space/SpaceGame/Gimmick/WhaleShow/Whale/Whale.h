#pragma once
#include <Animation/BoneCapsule.h>
#include <Animation/SkeletonAnimator.h>
#include <Ocean/OceanSystem.h>
#include <Render/Buffer/BufferContainer.h>
#include <Render/InstancedModelRenderer.h>
#include <Render/SkinnedModelRenderer.h>
#include <Utility/Matrix.h>
#include <Utility/Vector.h>
#include <cstdint>
#include <map>
#include <memory>
#include <string>
#include <vector>

class BinaryManager;

namespace SHEngine {
	class ModelManager;
}

/// @brief 海で暴れるクジラ。モデルに入っているアニメーションを1回だけ再生し、ボーンに沿わせたカプセルで水を動かす。
/// いつ始めるかは WhaleShow が決める
///
/// モデルの約束 (Blender で作るとき):
///   - 高さ 0 が海面。移動もアニメーションに含める
///   - 始めから終わりまでを1つのアニメーションにする
///   - 太さを持つボーンは kMaxCapsules 本まで (超えたら、小さいものから水を動かさなくなる)
class Whale {
public:

	/// @brief このフレームに起きたこと
	enum class Event {
		None,
		Breach,		// 体が水面から飛び出した
		Landing,	// 体や尾が、勢いよく水面に落ちた
	};

	/// @param container バッファの作成先 (非所有)
	explicit Whale(SHEngine::BufferContainer* container);

	void Initialize(SHEngine::ModelManager* modelManager);

	/// @brief アニメーションを最初から再生する
	void Start(OceanSystem& ocean);
	/// @brief 途中でもクジラを消す。飛んでいる飛沫と波はそのまま残る
	void Stop(OceanSystem& ocean);
	bool IsPlaying() const { return isPlaying_; }
	/// @brief ImGui で一時停止しているか (時刻のスライダーを動かしたときも止まる)
	bool IsPaused() const { return isPaused_; }

	/// @brief アニメーションの時刻 [s]。「再生の速さ」を掛けた後の時刻
	float GetTime() const { return time_; }
	float GetDuration() const { return animator_.GetDuration(); }
	/// @brief 再生中なら、時刻を動かして一時停止する (ImGui の時刻スライダーと同じ)
	void Seek(float time);

	/// @brief クジラの親行列 (行ベクトル v * M)。高さ 0 を水面に合わせること。Update より前に呼ぶ
	void SetParentMatrix(const Matrix4x4& matrix) { parentMatrix_ = matrix; }

	/// @brief アニメーションを進め、カプセルを海に置く。OceanSystem::Update より前に呼ぶ
	/// @note 水面の高さを海から取るので、海の設定を変えた後に呼ぶ
	Event Update(float deltaTime, OceanSystem& ocean);

	/// @brief 深い所で透けるので、不透明なものより後に描く
	void Draw(DCC* dcc, const Camera* camera);

	/// @brief 調整値を保存する / 読み込む (Compiled/Binary/Whale.bin)
	bool SaveData() const;
	bool LoadData();

	void DrawImGui();

private:

	static inline const std::string kModelName = "WhaleRig";

	// 0 番は、海の試し用のカプセルが使う
	static constexpr uint32_t kFirstBodyIndex = 1;
	static constexpr uint32_t kMaxCapsules = OceanSystem::kMaxBodies - kFirstBodyIndex;

	/// @brief 調整値。実行中状態は含めない
	struct Data {
		static constexpr uint32_t kVersion = 2;	// 1 は粒で描いていたクジラ
		static inline const std::string kFileName = "Whale.bin";

		// ---- 配置 ----
		Vector3 offset = { 0.0f, 0.0f, 0.0f };	// 親から見た位置 (親は海の中心)
		float yaw = 0.0f;						// [rad]
		float scale = 2.0f;

		// ---- 再生 ----
		float speed = 1.0f;
		float fadeInTime = 1.0f;	// 始まりに、水中で現れるまでの時間 [s]

		// ---- 潜っていくときの消え方 ----
		float diveTime = 12.6f;		// アニメーションのこの時刻から、深い所を透明にする [s]
		float fadeDepth = 4.0f;		// 水面からこの深さで透明になり始める
		float fadeRange = 12.0f;	// さらにこれだけ深いと、完全に透明になる

		// ---- 見た目 ----
		float brightness = 1.0f;

		// ---- 水を動かすカプセル ----
		float radiusScale = 1.0f;
		std::map<std::string, float> boneRadiusScales;	// ボーンの名前 -> 太さの倍率。1 のものは入れない

		// ---- イベント ----
		float landingSpeed = 8.0f;	// これより速く水面に落ちたら Landing [m/s]

		void Save(BinaryManager& manager) const;
		bool Load(BinaryManager& manager);
		void Validate();
	};

	/// @brief Whale.PS.hlsl の WhaleConfig と同じ並び
	struct DrawConfig {
		float waterLevel = 0.0f;
		float fadeDepth = 0.0f;
		float fadeRange = 0.0f;
		float depthFade = 0.0f;
		float opacity = 0.0f;
		float brightness = 1.0f;
		Vector2 padding;
	};
	static_assert(sizeof(DrawConfig) == 32, "Whale.PS.hlsl の WhaleConfig と合わせる");

	float GetBoneRadiusScale(const std::string& bone) const;
	void RemoveBodies(OceanSystem& ocean);
	/// @brief ボーンのカプセルをワールドに置き、海に渡す
	void UpdateBodies(const Matrix4x4& world, OceanSystem& ocean);
	/// @brief カプセルが水面をまたいだかを調べる
	Event CheckWaterCrossing(float deltaTime, float waterLevel);
	void UpdateCapsuleRenderer();

	SHEngine::BufferContainer* container_ = nullptr;
	Data data_;
	Matrix4x4 parentMatrix_ = Matrix4x4::Identity();

	SkeletonAnimator animator_;
	std::unique_ptr<SkinnedModelRenderer> renderer_;
	SHEngine::GPUBuffer* drawConfigBuffer_ = nullptr;
	std::vector<BoneCapsule> capsules_;			// 大きい順
	std::vector<OceanSystem::Body> bodies_;		// capsules_ と同じ並び (ワールド)

	// ---- 実行中状態 (保存しない) ----
	bool isPlaying_ = false;
	bool isPaused_ = false;
	float time_ = 0.0f;
	std::vector<float> previousHeights_;	// カプセルの中心の高さ。始めた直後は空
	float landingCooldown_ = 0.0f;

	// ---- 調整用 (保存しない) ----
	bool showCapsules_ = false;
	std::unique_ptr<InstancedModelRenderer> capsuleRenderer_;
	std::vector<ModelInstance> capsuleInstances_;
};
