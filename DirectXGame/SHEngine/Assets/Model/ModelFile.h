#pragma once
#include "ModelData.h"
#include <string>
#include <unordered_map>
#include <vector>

namespace SHEngine {

	/**
	 * @brief モデルファイルを読む。原本から取り出したデータを、変換済みファイルとして保存しておく
	 *
	 *   Assets/Model/Gear/Gear.obj (と同じフォルダの.mtlなど) → Compiled/Model/Gear.model.dat
	 *
	 * 変換済みがあればAssimpを使わずに読める。原本の更新日時が変わったときだけ作り直す。
	 */
	namespace ModelFile {

		struct Data {
			ModelData model;	///< テクスチャは未読み込み(パスだけ)
			std::unordered_map<std::string, Animation> animations;
		};

		// @param directory "Assets/"から始まる、モデルファイルの入ったフォルダ
		// @return 原本も変換済みも無い、または読み込めなければfalse
		bool Load(const std::string& directory, Data& out);

		// @brief 原本のうち、新規・変更されたものをすべて変換する
		void UpdateAll();

		// @brief モデル名の一覧(Assets/Model/ からの相対パス)。変換済みしか無いモデルも含む。名前順
		std::vector<std::string> SearchNames();

	} // namespace ModelFile

} // namespace SHEngine
