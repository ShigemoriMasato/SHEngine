#pragma once
#include <Compute/Graph/Node/GraphNode.h>
#include <set>
#include <string>
#include <vector>

// ノード編集画面の共通の小物。ノードのDrawProperties/DrawContextMenuから使う
// 実体は ComputeGraphEditor.cpp。USE_IMGUIが有効なときだけ定義される
#ifdef USE_IMGUI

namespace SHEngine {
	class ComputeTrigger;
}

namespace SHEngine::GraphEditor {

	// @brief キャンバスの左上に数秒メッセージを出す
	void ShowMessage(const std::string& message);
	// @brief Enterかフォーカスが外れたときに確定する文字列入力。変わったらtrue
	bool InputString(const char* label, std::string& value);
	// @brief シェーダーを選ぶメニュー (BeginPopup/BeginMenuの中で呼ぶ)。選ばれたらパスを返す
	std::string DrawShaderMenu();

	// @brief 名前のグラフを使っている、生存中のComputeTrigger
	std::vector<ComputeTrigger*> LiveTriggers(const std::string& graphName);
	// @brief 表示に使う引数(最初に見つかった生存中のTriggerのもの)。なければnullptr
	const ComputeArguments* PreviewArguments(const std::string& graphName);
	// @brief 生存中のTriggerでBindされている引数のバッファ(最初に見つかったもの)
	GPUBuffer* FindBoundArgument(const std::string& graphName, const std::string& argumentName);
	// @brief 生存中のTriggerでBindされている引数の名前
	std::set<std::string> BoundArgumentNames(const std::string& graphName);
	// @brief 生存中のTriggerでSetCountされている数の名前
	std::set<std::string> BoundCountNames(const std::string& graphName);
	// @brief 名前の一覧をボタンで並べ、押されたものをvalueに入れる。変わったらtrue
	bool NameButtons(const std::set<std::string>& names, std::string& value);

	// @brief "CBV 16x1" のような、バッファの種類と大きさ
	std::string BufferTypeText(const GPUBuffer* buffer);
	// @brief レジスタの接頭辞 (b/t/u)
	const char* PinPrefix(SlotRequest::Type type);
	// @brief ピンの種類ごとの色
	uint32_t PinColor(SlotRequest::Type type);
	// @brief "Particle/Update.CS.hlsl" → "Update"
	std::string ShaderStem(const std::string& shaderName);

}

#endif
