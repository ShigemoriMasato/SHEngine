#pragma once
#include <Tool/Logger/Logger.h>

namespace SoundCueEditorLog {

	/// @brief SoundCueEditor 関連(エディタ・入出力・プレイヤー)共通のロガー。
	/// ファイル(Logs/SoundCueEditor/)とデバッグ出力に出る
	inline const Logger& Get() {
		static const Logger logger = GetLogger("SoundCueEditor");
		return logger;
	}

}
