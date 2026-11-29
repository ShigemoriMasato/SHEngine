#pragma once
#include <Tool/Logger/Logger.h>

namespace PathProfileEditorLog {

	/// @brief PathProfileEditor 関連(エディタ・入出力)共通のロガー。
	/// ファイル(Logs/PathProfileEditor/)とデバッグ出力に出る
	inline const Logger& Get() {
		static const Logger logger = GetLogger("PathProfileEditor");
		return logger;
	}

}
