#pragma once
#include <Tool/Binary/BinaryManager.h>
#include "PathProfile.h"
#include <string>
#include <vector>

class BinaryManager;

/// @brief PathProfile(部品構成)の保存と読み込み(BinaryManager を使用)。エディタに依存しないのでゲーム本体からも使える。
///
/// 保存先: Compiled/Binary/PathProfile/<名前>.bin
///
/// フォーマット(BinaryManager の Register 順):
///   string  "PathProfile"(識別子)
///   uint32  formatVersion
///   uint32  partCount
///   [ string name, uint32 type, bool enabled,
///     float range.begin, float range.end, bool range.followLength,
///     Vector3 offset, Vector3 rotation, Vector3 scale,
///     float perMeter, uint32 perInstance, Vector4 color,
///     string mask.texture, uint32 channel, float threshold, bool invert, bool flipX, bool flipY,
///     string model,
///     float interval, float startOffset, bool bend ] × partCount
class PathProfileIO {
public:

	/// @brief 現在のフォーマットバージョン。項目を追加したら上げ、Read で分岐する
	static constexpr uint32_t kFormatVersion = 1;

	static inline const std::string kBinaryRoot = BinaryManager::kDefaultBasePath;
	static inline const std::string kProfileRoot = "PathProfile/";
	static inline const std::string kExtension = ".bin";

	/// @brief ゲーム本体から呼ぶ読み込み関数
	static bool Load(PathProfile& outProfile, const std::string& name);
	/// @brief 保存する(ディレクトリが無ければ作る)
	static bool Save(const PathProfile& profile, const std::string& name);
	/// @brief 保存ファイルを削除する
	static bool Remove(const std::string& name);

	/// @brief BinaryManager へ書き込む / から読み込む(他のデータと同じファイルに入れたい場合用)
	static void Write(BinaryManager& bin, const PathProfile& profile);
	static bool Read(BinaryManager& bin, PathProfile& outProfile);

	/// @brief 保存されている部品構成の名前一覧
	static std::vector<std::string> ListItems();

	/// @brief BinaryManager に渡す相対パス(PathProfile/<名前>.bin)
	static std::string GetRelativePath(const std::string& name);
	/// @brief 実際のディレクトリ(Compiled/Binary/PathProfile/)
	static std::string GetDirectory();

private:

	static bool EnsureDirectory();

	static inline const std::string kSignature = "PathProfile";
};
