#pragma once
#include <DirectXTex/DirectXTex.h>
#include <string>
#include <vector>

namespace SHEngine {

	/**
	 * @brief テクスチャ画像を読む。原本はDDS(BC7)に圧縮し、変換済みファイルとして保存しておく
	 *
	 *   Assets/Texture/noise0.png → Compiled/Texture/noise0.png.dat (中身はDDS)
	 *
	 * 圧縮には時間がかかるので、原本の更新日時が変わったときだけやり直す。
	 */
	namespace TextureFile {

		// @param filePath Assets/以下のパス。"Texture/noise0.png"など
		// @return 原本も変換済みも無い、または読み込めなければfalse
		bool Load(const std::string& filePath, DirectX::ScratchImage& out);

		// @brief 原本のうち、新規・変更されたものをすべて変換する
		void UpdateAll();

		// @brief Assets/Texture/ にある(または変換済みだけがある)pngの、Assets/以下のパスを返す
		std::vector<std::string> SearchPaths();

	} // namespace TextureFile

} // namespace SHEngine
