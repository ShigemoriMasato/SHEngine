#pragma once
#include <Utility/Vector.h>
#include <cstdint>
#include <map>
#include <string>

/// @brief ゲームの進行状況。ファイルの形だけを知っていて、中身を集める・反映するのは SpaceGame が行う。
/// 調整値 (Compiled/Binary/) とは分けて、Compiled/SaveData/ に保存する。提出物からは CreateSubmit.bat が取り除く
struct SpaceSaveData {
	static constexpr uint32_t kVersion = 1;

	Vector3 playerPosition = {};
	float cameraYaw = 0.0f;
	float cameraPitch = 0.0f;
	// ギミックの名前 -> 進行状況。名前で探すので、ギミックを増減しても他のものは読める
	std::map<std::string, std::string> gimmicks;

	/// @brief 保存する。書いている途中で落ちても、前のセーブは残る
	bool Save() const;
	/// @brief 読み込む。ファイルが無い・壊れているときは何も変えずに false
	bool Load();

	static bool Exists();
	static void Delete();
};

/// @brief 開発中だけ使う設定。人によって変えたいので、セーブデータと同じ場所に置く
namespace SpaceSaveOption {
	/// @brief 起動時の読み込みと自動保存をするか。保存されていなければ true
	bool LoadAutoSave();
	void SaveAutoSave(bool enabled);
}
