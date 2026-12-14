#pragma once
#include <Utility/DataStructures.h>
#include <Utility/Operator.h>
#include <cstdint>
#include <string>
#include <vector>

// ImGuiに依存しない「部品構成」のデータ層。ゲーム本体(リリースビルド)からも使用する。
//
// 部品構成(PathProfile) = 曲線に沿って並べる部品(PathPart)のリスト。曲線(BezierPath)とは別のデータで、
// オブジェクト側で「どの曲線に・どの部品構成を使うか」を組み合わせる。
//
// 部品は種類に関係なく、すべてのブロック(範囲・ローカル調整・パーティクル・マスク・モデル・周期)を持つ。
// 種類によって使うブロックが変わるだけなので、ブロック単位で別の種類の部品へコピーできる。
//
// 座標の約束: ローカル座標は x: 右, y: 上, z: 前(曲線の進む向き)。単位は m

/// @brief 部品の種類
enum class PathPartType : uint32_t {
	kContinuous,	// 連続: マスクテクスチャの断面を曲線に沿って押し出す(レール、手すり)
	kPeriodic,		// 周期: モデルを一定間隔で並べる(枕木、柱、装飾)
	kCount,
};

/// @brief 曲線上のどこからどこまでに置くか
struct PathPartRange {
	/// @brief 開始位置[m]
	float begin = 0.0f;
	/// @brief 終了位置[m](followLength が false のときだけ使う)
	float end = 10.0f;
	/// @brief 終了位置を曲線の全長に合わせる
	bool followLength = true;

	/// @brief 全長 length の曲線での実際の範囲
	void Resolve(float length, float& outBegin, float& outEnd) const;

	bool operator==(const PathPartRange& other) const = default;
};

/// @brief ローカル座標での調整
/// @note 連続: offset.xy = 断面上の位置, scale.xy = 断面の幅と高さ[m], rotation.z = 断面内の回転(度)
///       周期: offset / rotation(度, XYZ) / scale をそのままモデルにかける
struct PathPartTransform {
	Vector3 offset = { 0.0f, 0.0f, 0.0f };
	Vector3 rotation = { 0.0f, 0.0f, 0.0f };
	Vector3 scale = { 1.0f, 1.0f, 1.0f };

	bool operator==(const PathPartTransform& other) const;
};

/// @brief パーティクルの数と見た目
struct PathPartParticle {
	/// @brief 連続: 1m あたりの数
	float perMeter = 1000.0f;
	/// @brief 周期: 1個あたりの数
	uint32_t perInstance = 200;
	Vector4 color = { 1.0f, 1.0f, 1.0f, 1.0f };

	bool operator==(const PathPartParticle& other) const;
};

/// @brief 連続: 断面の形を決めるマスクテクスチャ
struct PathPartMask {
	/// @brief TextureManager のファイルパス("Texture/xxx.png")。空なら断面全体
	std::string texture;
	/// @brief 使うチャンネル(0: R, 1: G, 2: B, 3: A)
	uint32_t channel = 0;
	/// @brief この値以上を「中」とみなす
	float threshold = 0.5f;
	bool invert = false;
	bool flipX = false;
	bool flipY = false;

	bool operator==(const PathPartMask& other) const = default;
};

/// @brief 周期: 並べるモデル
struct PathPartModel {
	/// @brief ModelManager のモデル名("Gear" など、Assets/Model/ からのフォルダ名)
	std::string model;

	bool operator==(const PathPartModel& other) const = default;
};

/// @brief 周期: 並べ方
struct PathPartPeriodic {
	/// @brief 間隔[m]
	float interval = 1.0f;
	/// @brief 範囲の開始から最初の1個までの距離[m]
	float startOffset = 0.0f;
	/// @brief モデルを曲線に沿って曲げるか(false なら 1個ごとに中心のフレームで置く)
	bool bend = false;

	bool operator==(const PathPartPeriodic& other) const = default;
};

/// @brief パスに沿って出すパーティクルの部品1つ
struct PathPart {
	std::string name;
	PathPartType type = PathPartType::kContinuous;
	/// @brief false ならパーティクルを出さない
	bool enabled = true;

	PathPartRange range;
	PathPartTransform transform;
	PathPartParticle particle;
	PathPartMask mask;
	PathPartModel model;
	PathPartPeriodic periodic;

	/// @brief 周期: 全長 length の曲線に並ぶ個数
	uint32_t GetInstanceCount(float length) const;
	/// @brief 周期: index 個目の位置[m]
	float GetInstancePosition(uint32_t index, float length) const;
	/// @brief 全長 length の曲線で使うパーティクルの数(無効なら 0)
	uint32_t GetParticleCount(float length) const;
	/// @brief 全長に追従する部品の、1m あたりのパーティクルの数(追従しない・無効なら 0)
	float GetParticlesPerMeter() const;

	bool operator==(const PathPart& other) const = default;
};

/// @brief 部品構成
struct PathProfile {
	std::vector<PathPart> parts;

	/// @brief 全長 length の曲線で使うパーティクルの合計
	uint32_t GetParticleCount(float length) const;

	bool operator==(const PathProfile& other) const = default;
};

/// @brief 種類の表示名
const char* ToString(PathPartType type);
