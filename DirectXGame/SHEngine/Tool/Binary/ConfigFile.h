#pragma once
#include <Tool/Binary/BinaryManager.h>
#include <Utility/Vector.h>
#include <cstdint>
#include <stdexcept>
#include <string>

// ゲーム設定(Config)をBinaryManagerで保存・読み込みする共通処理。
// 各Configは次の3関数を持つ。
//   void Save(BinaryManager&) const : 先頭に kVersion(uint32_t)、続けて全フィールドを固定順で Register する
//   bool Load(BinaryManager&)       : Save と同じ順で Reverse する。バージョン不一致なら false
//                                     項目を足すときは kVersion を上げて末尾に足し、旧バージョンでは読まずに既定値のままにする
//   void Validate()                 : NaN/Inf は宣言時の既定値へ戻し、範囲外の値は許容範囲へ Clamp する
// 保存先は BinaryManager の基準パス(Compiled/Binary/)直下。ファイル名は Config ごとに一意にする。
// 実行中状態(HP現在値・位置・速度・タイマー・コンテナ等)は保存しない。
namespace ConfigFile {

	/// @brief 設定を読み込む。ファイル欠損・未対応のバージョン・データの過不足がある場合は config を変更せず false を返す(既定値を維持)
	template<typename T>
	bool Load(const std::string& fileName, T& config) {
		BinaryManager file;
		if (!file.Boot(fileName)) {
			return false;
		}

		T loaded{};
		// 型違い・データ不足は IsFailed、余分なデータ(旧形式・破損)は IsEnd で弾き、既定値を維持する
		if (!loaded.Load(file) || file.IsFailed() || !file.IsEnd()) {
			return false;
		}
		loaded.Validate();
		config = loaded;
		return true;
	}

	/// @brief 設定を保存する。書き込みに失敗した場合は false(例外は外へ出さない)
	template<typename T>
	bool Save(const std::string& fileName, const T& config) {
		BinaryManager file;
		config.Save(file);
		try {
			file.Write(fileName);
		} catch (const std::exception&) {
			return false;
		}
		return true;
	}

	/// @brief バージョン値を読み、一致するか判定する
	bool ReadVersion(BinaryManager& manager, uint32_t expected);
	/// @brief バージョン値を読み、[minVersion, maxVersion] に収まるか判定する。読んだ値は version に返す(旧形式の移行用)
	bool ReadVersion(BinaryManager& manager, uint32_t minVersion, uint32_t maxVersion, uint32_t& version);

	/// @brief 非有限なら fallback、そうでなければ [minValue, maxValue] へ Clamp
	float Sanitize(float value, float minValue, float maxValue, float fallback);
	/// @brief 非有限成分を含むなら fallback
	Vector2 Sanitize(const Vector2& value, const Vector2& fallback);
	/// @brief 非有限なら fallback、そうでなければ各成分を [0, 1] へ Clamp
	Vector4 SanitizeColor(const Vector4& value, const Vector4& fallback);
	/// @brief 範囲外なら Clamp する
	int32_t Sanitize(int32_t value, int32_t minValue, int32_t maxValue);
	uint32_t Sanitize(uint32_t value, uint32_t minValue, uint32_t maxValue);
}
