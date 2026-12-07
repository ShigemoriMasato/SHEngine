#pragma once
#include <Space/SpaceGame/Area/AreaShape.h>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

class BinaryManager;

/// @brief エリアトリガーの範囲1つ分(トリガー名 + フェード距離 + 形状)。
/// 形状は生成時に決め、あとから別の形状には変えない
struct AreaTriggerVolume {

	static constexpr float kMaxFadeDistance = 10000.0f;

	std::string trigger;				// 所属するトリガー(AreaTriggerNames.h で定義したもの)
	float fadeDistance = 0.0f;			// 形状の外側で影響度が 1 から 0 になるまでの距離。0 なら内外だけで切り替わる
	std::unique_ptr<AreaShape> shape;	// 常に非null(Load失敗時を除く)

	AreaTriggerVolume() = default;
	AreaTriggerVolume(const AreaTriggerVolume& other);
	AreaTriggerVolume& operator=(const AreaTriggerVolume& other);
	AreaTriggerVolume(AreaTriggerVolume&&) noexcept = default;
	AreaTriggerVolume& operator=(AreaTriggerVolume&&) noexcept = default;

	/// @brief 影響度。内側なら 1、外側は fadeDistance かけて 0 へ下がる
	float GetInfluence(const Vector3& point) const;

	void Save(BinaryManager& manager) const;
	/// @brief 未知の形状名・破損なら false
	bool Load(BinaryManager& manager);
	/// @brief NaN/Infは既定値へ、範囲外はClampする
	void Validate();
};

/// @brief エリアトリガーのファイル。全ボリュームを並び順どおりに保存する
namespace AreaTriggerFile {

	constexpr uint32_t kVersion = 1;
	inline const std::string kFileName = "AreaTriggerVolumes.bin";
	constexpr uint32_t kMaxCount = 4096;

	/// @brief 読み込む。ファイル欠損・バージョン違い・破損の場合は out を変更せず false
	bool Load(std::vector<AreaTriggerVolume>& out);
	/// @brief 保存する。失敗時は false(例外は外へ出さない)
	bool Save(const std::vector<AreaTriggerVolume>& volumes);
}
