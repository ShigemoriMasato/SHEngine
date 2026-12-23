#pragma once
#include "SoundCueAsset.h"
#include <string>
#include <vector>

class BinaryManager;

/// @brief SoundCueAsset の保存と読み込み(BinaryManager を使う)。エディタに依存しないのでゲーム本体からも使える。
///
/// 保存先: Compiled/Binary/SoundCueEditor/<カテゴリー名>/<アイテム名>.bin
///
/// フォーマット(BinaryManager の Register 順):
///   string  "SoundCueAsset"(識別子)
///   uint32  formatVersion
///   float   duration
///   uint32  cueCount
///   [ float time, string soundPath, float volume, float pitch ] × cueCount
class SoundCueAssetIO {
public:

	/// @brief 今のフォーマットバージョン。項目を追加したら上げ、Read で分ける
	static constexpr uint32_t kFormatVersion = 1;

	static inline const std::string kBinaryRoot = "Compiled/Binary/";
	static inline const std::string kRoot = "SoundCueEditor/";
	static inline const std::string kExtension = ".bin";

	/// @brief ゲーム本体から呼ぶ読み込み関数
	static bool Load(SoundCueAsset& outAsset, const std::string& categoryName, const std::string& itemName);
	/// @brief 保存する(フォルダが無ければ作る)
	static bool Save(const SoundCueAsset& asset, const std::string& categoryName, const std::string& itemName);

	static void Write(BinaryManager& bin, const SoundCueAsset& asset);
	static bool Read(BinaryManager& bin, SoundCueAsset& outAsset);

	/// @brief カテゴリー内のアイテム名一覧(拡張子 .bin のファイル名)
	static std::vector<std::string> ListItems(const std::string& categoryName);

	/// @brief BinaryManager に渡す相対パス(SoundCueEditor/<カテゴリー>/<アイテム>.bin)
	static std::string GetRelativePath(const std::string& categoryName, const std::string& itemName);
	/// @brief 実際のフォルダ(Compiled/Binary/SoundCueEditor/<カテゴリー>/)
	static std::string GetDirectory(const std::string& categoryName);
	/// @brief フォルダを作る(BinaryManager は Compiled/Binary/ 直下しか作らないため)
	static bool EnsureDirectory(const std::string& categoryName);

private:

	static inline const std::string kSignature = "SoundCueAsset";
};
