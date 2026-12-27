#pragma once

/// @brief インタラクトエリアの名前。増やすときはここに足し、使うギミックの OnInitialize で既定の配置と一緒に登録する。
/// ファイルには文字列で保存するため、名前を変えると保存した配置は使われず、既定の配置に戻る
namespace InteractAreaName {
	inline constexpr const char* kWall = "Wall";	// スタート地点の壁の前
	inline constexpr const char* kWhale = "Whale";	// 海のほとり。クジラが現れる
	inline constexpr const char* kRubbleDash = "RubbleDash";	// ミニゲーム「突っ切る」の入口
}
