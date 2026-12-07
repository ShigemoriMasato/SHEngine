#pragma once

/// @brief 移動制限のグループ名。グループを増やすときはここに足し、
/// SpaceGame::RegisterMoveLimitGroups で初期状態(有効/無効)と一緒に登録する。
/// ファイルには文字列で保存するため、名前を変えると既存の配置はどのグループにも属さなくなる(Editorに unregistered と出る)
namespace MoveLimitGroup {
	inline constexpr const char* kStage = "Stage";	// ステージ全体の範囲・障害物(常時有効)
	inline constexpr const char* kStartPoint = "StartPoint";	// スタート地点の壁と道
}
