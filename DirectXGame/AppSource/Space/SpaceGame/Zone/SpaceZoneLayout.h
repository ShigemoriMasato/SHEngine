#pragma once
#include <Utility/Vector.h>
#include <cstdint>
#include <string>
#include <vector>

class BinaryManager;

/// @brief ゾーン1つ分の配置。Editorで編集してファイルへ保存する。
/// コード側で AddZone に渡したものが既定値になり、ファイルに無いゾーンはそれを使う
struct SpaceZoneLayout {
	Vector3 position = { 0.0f, 0.0f, 0.0f };	// 円柱の底面の中心(ワールド)
	float radius = 5.0f;						// 円柱の半径(ワールド単位, 0.1～1000)
	float height = 5.0f;						// 円柱の高さ(ワールド単位, 0.1～1000)。底面から上へ伸びる
	float cooldown = 5.0f;						// イベント終了後、再び表示・受付するまでの秒数(0～3600)

	void Save(BinaryManager& manager) const;
	bool Load(BinaryManager& manager);
	/// @brief NaN/Infは fallback の値へ、範囲外はClampする
	void Validate(const SpaceZoneLayout& fallback);
	/// @return 値を変更したら true
	bool DrawImGui();

	/// @brief 点が円柱の内側にあるか(境界を含む)
	bool Contains(const Vector3& point) const;
	/// @brief 円柱の中心(高さの中間)
	Vector3 GetCenter() const;
};

/// @brief ゾーン配置ファイル。名前と配置の組を並び順(=ガイド線の順番)どおりに保存する
namespace SpaceZoneLayoutFile {

	constexpr uint32_t kVersion = 1;
	inline const std::string kFileName = "SpaceZoneLayouts.bin";
	constexpr uint32_t kMaxCount = 1024;

	struct Entry {
		std::string name;
		SpaceZoneLayout layout;
	};

	/// @brief 読み込む。ファイル欠損・バージョン違い・破損の場合は out を変更せず false
	bool Load(std::vector<Entry>& out);
	/// @brief 保存する。失敗時は false(例外は外へ出さない)
	bool Save(const std::vector<Entry>& entries);
}
