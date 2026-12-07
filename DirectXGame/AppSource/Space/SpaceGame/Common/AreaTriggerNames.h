#pragma once

/// @brief エリアトリガーの名前。増やすときはここに足し、SpaceGame::RegisterAreaTriggers で登録する。
/// ファイルには文字列で保存するため、名前を変えると既存の配置はどのトリガーにも属さなくなる(Editorに unregistered と出る)
namespace AreaTriggerName {
	inline constexpr const char* kTitle = "Title";	// タイトルが集まる範囲
}
