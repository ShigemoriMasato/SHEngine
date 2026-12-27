#pragma once
#include <Common/Player/PlayerModel.h>
#include <Utility/Vector.h>
#include <cstdint>
#include <string>

class BinaryManager;

/// @brief SpacePlayerの調整値。実行中状態(位置・速度)は含めない
struct SpacePlayerConfig {
	// v2: startPosition を追加 (v1 も読める)
	static constexpr uint32_t kVersion = 2;
	static inline const std::string kFileName = "SpacePlayerConfig.bin";

	float horizontalSpeed = 10.0f;	// XZ平面の最大速度(ワールド単位/秒, 0～1000)。即時反映
	float verticalSpeed = 8.0f;		// 上昇・下降の最大速度(ワールド単位/秒, 0～1000)。即時反映
	float responsiveness = 8.0f;	// 目標速度への追従の鋭さ(1/秒, 0.1～100)。大きいほどキビキビ動く。即時反映
	float radius = 0.5f;			// 描画半径(ワールド単位, 0.05～100)。即時反映
	Vector3 startPosition = { 0.0f, 0.0f, 0.0f };	// ゲーム開始時の位置(ワールド単位)。次の初期化・Reset Position で反映

	void Save(BinaryManager& manager) const;
	bool Load(BinaryManager& manager);
	void DrawImGui();
	/// @brief NaN/Infは既定値へ、範囲外はClampする
	void Validate();
};

/// @brief 宇宙空間を移動する白い球。入力(ワールド方向)から速度・位置を更新するだけで、描画は持たない
class SpacePlayer {
public:

	void Initialize();

	/// @param moveWorld XZ平面上の移動方向(ワールド, x = X, y = Z)。長さ0～1
	/// @param vertical 上下入力(-1～1)
	void Update(float deltaTime, const Vector2& moveWorld, float vertical);

	void DrawImGui();
	/// @brief 調整値をファイルに保存する
	void SaveConfig() const;

	const Vector3& GetPosition() const { return position_; }
	/// @brief 移動制限などで補正した位置を反映する(速度は変えない)
	void SetPosition(const Vector3& position) { position_ = position; }
	/// @brief 止まった状態で position に置く(セーブの復元用)
	void Warp(const Vector3& position);
	const Vector3& GetVelocity() const { return velocity_; }
	float GetRadius() const { return config_.radius; }
	/// @brief PlayerModel に渡す今の状態
	PlayerPose GetPose() const { return { position_, velocity_, config_.radius }; }

private:

	SpacePlayerConfig config_{};

	Vector3 position_ = { 0.0f, 0.0f, 0.0f };
	Vector3 velocity_ = { 0.0f, 0.0f, 0.0f };
};
