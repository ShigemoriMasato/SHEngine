#pragma once
#include <Space/SpaceGame/MoveLimit/MoveLimitShape.h>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

class BinaryManager;

/// @brief プレイヤーの移動を制限する範囲1つ分(所属グループ + モード + 形状)。
/// 形状は生成時に決め、あとから別の形状には変えない
struct MoveLimitVolume {

	enum class Mode : uint32_t {
		KeepInside,		// 範囲の内側に閉じ込める
		KeepOutside,	// 範囲の外側へ押し出す
	};

	std::string group;						// 所属グループ(MoveLimitGroups.h で定義したもの)
	Mode mode = Mode::KeepOutside;
	std::unique_ptr<MoveLimitShape> shape;	// 常に非null(Load失敗時を除く)

	MoveLimitVolume() = default;
	MoveLimitVolume(const MoveLimitVolume& other);
	MoveLimitVolume& operator=(const MoveLimitVolume& other);
	MoveLimitVolume(MoveLimitVolume&&) noexcept = default;
	MoveLimitVolume& operator=(MoveLimitVolume&&) noexcept = default;

	void Save(BinaryManager& manager) const;
	/// @brief 未知の形状名・破損なら false
	bool Load(BinaryManager& manager);

	static const char* ToString(Mode value);
};

/// @brief 移動制限ファイル。全ボリュームを並び順どおりに保存する
namespace MoveLimitFile {

	// v2: 形状を継承で表すようにした(v1 は読まない)
	constexpr uint32_t kVersion = 2;
	inline const std::string kFileName = "MoveLimitVolumes.bin";
	constexpr uint32_t kMaxCount = 4096;

	/// @brief 読み込む。ファイル欠損・バージョン違い・破損の場合は out を変更せず false
	bool Load(std::vector<MoveLimitVolume>& out);
	/// @brief 保存する。失敗時は false(例外は外へ出さない)
	bool Save(const std::vector<MoveLimitVolume>& volumes);
}
