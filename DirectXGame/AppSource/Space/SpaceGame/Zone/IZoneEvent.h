#pragma once
#include <Render/Command/DirectCommandContext.h>
#include <functional>
#include <string>

namespace SHEngine { class Engine; }
class Camera;
class KeyManager;
class ImGuiWindowManager;
class SpacePlayer;
class SpaceCameraController;
struct SpaceInput;
struct SpaceZoneLayout;

/// @brief イベントから使えるもの一式。ポインタはイベントが生きている間ずっと有効
struct ZoneContext {
	SHEngine::Engine* engine = nullptr;
	const KeyManager* keyManager = nullptr;
	ImGuiWindowManager* imguiManager = nullptr;	// 登録したらイベントのデストラクタで Remove すること
	SpacePlayer* player = nullptr;
	SpaceCameraController* camera = nullptr;
	const SpaceInput* input = nullptr;			// 直近フレームの入力(毎フレーム更新される)

	// ================- このゾーンの情報 -================
	const std::string* zoneName = nullptr;
	const SpaceZoneLayout* layout = nullptr;		// Editorで編集されると値が変わる

	/// @brief このゾーンのインスタンスを破壊する。実際の破棄はそのフレームの最後に行われる
	std::function<void()> requestDestroy;
};

/// @brief イベントの結果
enum class ZoneEventResult {
	Continue,	// 続ける
	Finish,		// 終わる(ゾーンはクールダウンに入り、しばらく非表示になる)
};

/// @brief ゾーンでInteractしたときに動く処理(ISceneライク)。
/// Interactしたフレームに生成と Initialize を行い、Update は次のフレームから呼ばれる
class IZoneEvent {
public:

	virtual ~IZoneEvent() = default;

	/// @param context イベントが生きている間有効
	virtual void Initialize(ZoneContext& context) = 0;
	virtual ZoneEventResult Update(float deltaTime) = 0;

	/// @brief 3D描画。ゾーンの描画の後に呼ばれる
	virtual void Draw([[maybe_unused]] DCC* dcc, [[maybe_unused]] const Camera* camera) {}
	/// @brief 毎フレームのImGui(Begin/Endは自分で行う)
	virtual void DrawImGui() {}

	/// @brief true の間はプレイヤーの移動入力を止める
	virtual bool TakesPlayerControl() const { return false; }
};
