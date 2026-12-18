#pragma once
#include <Tool/Binary/BinaryManager.h>
#include "BezierPath.h"
#include <string>
#include <vector>

class BinaryManager;

/// @brief BezierPath の保存と読み込み(BinaryManager を使用)。エディタに依存しないのでゲーム本体からも使える。
///
/// 保存先: Compiled/Binary/BezierPath/<パス名>.bin
///
/// フォーマット(BinaryManager の Register 順):
///   string  "BezierPath"(識別子)
///   uint32  formatVersion
///   bool    closed
///   uint32  upMode
///   uint32  pointCount
///   [ Vector3 position, Vector3 inHandle, Vector3 outHandle, float roll, uint32 handleMode ] × pointCount
class BezierPathIO {
public:

	/// @brief 現在のフォーマットバージョン。項目を追加したら上げ、Read で分岐する
	static constexpr uint32_t kFormatVersion = 1;

	static inline const std::string kBinaryRoot = BinaryManager::kDefaultBasePath;
	static inline const std::string kPathRoot = "BezierPath/";
	static inline const std::string kExtension = ".bin";

	/// @brief ゲーム本体から呼ぶ読み込み関数。kAuto のハンドルも計算済みの状態で返す
	static bool Load(BezierPath& outPath, const std::string& name);
	/// @brief 保存する(ディレクトリが無ければ作る)
	static bool Save(const BezierPath& path, const std::string& name);
	/// @brief 保存ファイルを削除する
	static bool Remove(const std::string& name);

	/// @brief BinaryManager へ書き込む / から読み込む(他のデータと同じファイルに入れたい場合用)
	static void Write(BinaryManager& bin, const BezierPath& path);
	static bool Read(BinaryManager& bin, BezierPath& outPath);

	/// @brief 保存されているパス名の一覧(拡張子 .bin のファイル名)
	static std::vector<std::string> ListItems();

	/// @brief ファイル名に使えない文字を '_' に置き換える。空なら "NewPath"
	static std::string SanitizeName(const std::string& name);

	/// @brief BinaryManager に渡す相対パス(BezierPath/<名前>.bin)
	static std::string GetRelativePath(const std::string& name);
	/// @brief 実際のディレクトリ(Compiled/Binary/BezierPath/)
	static std::string GetDirectory();

private:

	static bool EnsureDirectory();

	static inline const std::string kSignature = "BezierPath";
};
