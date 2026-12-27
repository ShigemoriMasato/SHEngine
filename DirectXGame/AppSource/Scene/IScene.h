#pragma once
#include <SHEngine.h>
#include "CommonData.h"
#include <Render/PostEffect/PostEffectContext.h>

/// @brief シーンの基底クラス。Updateで次のシーンを返すと切り替わる
class IScene {
public:

	virtual ~IScene() = default;

	virtual void Initialize() = 0;
	virtual std::unique_ptr<IScene> Update() = 0;
	virtual void Draw() = 0;

	/// @brief エンジンと共有データを受け取る。SceneManagerがInitializeの前に呼ぶ
	void Ready(SHEngine::Engine* engine, CommonData* commonData) {
		textureManager_ = engine->GetTextureManager();
		fontLoader_ = engine->GetFontLoader();
		modelManager_ = engine->GetModelManager();
		directContext_ = engine->GetDirectCommandContext();
		computeContext_ = engine->GetComputeCommandContext();
		input_ = engine->GetInput();
		engine_ = engine;
		commonData_ = commonData;

		if (commonData_->display) {
			initialized_ = true;
			auto size = commonData_->display->GetTextureData()->GetSize();
			pec_.Initialize((uint32_t)size.first, (uint32_t)size.second);
		}
	}

protected:

	/// @brief 描画先をメインのDisplayにする
	void DefaultPreDraw();
	/// @brief Displayをテクスチャ化して画面遷移をかけ、ImGui(ゲーム画面・各種ツール)を描画する
	void DefaultPostDraw();

	/// @brief DefaultPostDraw の中で、Display(ゲーム画面)のImGui描画の直後に呼ばれる。
	/// ギズモなどゲーム画面の上に重ねるものはここで描く(ImGuizmoの描画範囲は設定済み)
	virtual void DrawViewportImGui() {}

	CommonData* commonData_ = nullptr;

	SHEngine::TextureManager* textureManager_ = nullptr;
	SHEngine::FontLoader* fontLoader_ = nullptr;
	SHEngine::ModelManager* modelManager_ = nullptr;
	SHEngine::DirectCommandContext* directContext_ = nullptr;
	SHEngine::ComputeCommandContext* computeContext_ = nullptr;

	SHEngine::Input* input_ = nullptr;

	SHEngine::Engine* engine_ = nullptr;

private:

	bool initialized_ = false;
	PostEffectContext pec_;

};
