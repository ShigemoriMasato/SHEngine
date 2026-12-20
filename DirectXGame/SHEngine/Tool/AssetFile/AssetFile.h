#pragma once
#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <vector>

namespace SHEngine {

	/**
	 * @brief 素材の原本(Assets/)と、変換済み(Compiled/〜.dat)を読み書きする
	 *
	 *   Assets/Audio/BGM/Main.mp3 → Compiled/Audio/BGM/Main.mp3.dat
	 *
	 * 変換済みは、AssetCodecで変換したデータを BinaryManager で std::vector<uint8_t> として保存したもの。
	 * 原本はGitに含めず、変換済みだけを含める。パスはすべてUTF-8。
	 */
	namespace AssetFile {

		// ================- 中身をそのまま使う素材(Audio) -================

		// @brief ファイルの中身を読む。原本があれば原本、無ければ変換済みを使う
		// @param filePath "Assets/"から始まるパス(UTF-8)
		// @return どちらも無い、または変換済みが壊れていたらfalse
		bool Load(const std::string& filePath, std::vector<uint8_t>& out);

		// @brief フォルダ以下の原本のうち、新規・変更されたものを変換する。原本が無い環境では何もしない
		// @param directory "Assets/"から始まるフォルダ
		// @param extensions 対象の拡張子(小文字。".mp3"など)
		// @note 原本を消しても変換済みは消さない(原本を持っていない環境と区別できないため)
		void UpdateEncoded(const std::string& directory, const std::vector<std::string>& extensions);

		// ================- 加工してから保存する素材(Texture, Model) -================
		// 加工に時間がかかるため、中身ではなく更新日時で変更を調べる

		// @brief 変換済みファイルのパスを作る。"Assets/Texture/a.png" → "Compiled/Texture/a.png.dat"
		std::string ToEncodedPath(const std::string& originalPath);

		// @return ファイルが無ければnullopt
		std::optional<std::filesystem::file_time_type> GetLastWriteTime(const std::string& path);

		// @brief 変換済みが、更新日時 originalTime の原本から作られたものか
		// @note 新しさではなく一致で調べる。日時の古いファイルに差し替えた場合にも気づける
		bool IsUpToDate(const std::string& encodedPath, std::filesystem::file_time_type originalTime);

		// @brief 変換して保存し、更新日時を原本に合わせる
		bool SaveEncoded(const std::string& encodedPath, const std::vector<uint8_t>& data, std::filesystem::file_time_type originalTime);

		// @return ファイルが無い、または壊れていたらfalse
		bool LoadEncoded(const std::string& encodedPath, std::vector<uint8_t>& out);

		// @brief フォルダ以下を再帰的に探し、名前の末尾が suffixes(小文字)のどれかに一致するファイルのパスを返す
		std::vector<std::string> Search(const std::string& directory, const std::vector<std::string>& suffixes);

		// @brief 英字の大文字小文字を区別せず、まだ無ければ追加する
		void AddUnique(std::vector<std::string>& names, const std::string& name);

	} // namespace AssetFile

} // namespace SHEngine
