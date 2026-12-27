#pragma once

/// @brief エリアトリガーの名前。増やすときはここに足し、SpaceGame::RegisterAreaTriggers で登録する。
/// ファイルには文字列で保存するため、名前を変えると既存の配置はどのトリガーにも属さなくなる(Editorに unregistered と出る)
namespace AreaTriggerName {
	inline constexpr const char* kTitle = "Title";	// タイトルが集まる範囲
	inline constexpr const char* kTutorial = "Tutorial";	// 操作説明が集まる範囲
	inline constexpr const char* kStartTrain = "StartTrain";	// 橋の周りの地面が波打ちながら広がり、汽車が走る範囲
	inline constexpr const char* kWhale = "Whale";	// クジラの海が広がる範囲
	inline constexpr const char* kRubbleDash = "RubbleDash";	// ミニゲーム「突っ切る」のミニチュアが集まる範囲
}
