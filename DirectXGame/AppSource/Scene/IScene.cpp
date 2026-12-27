#include "IScene.h"
#include <Render/Buffer/ResourceRegistry.h>
#include <Compute/Graph/ComputeGraph.h>
#include <Core/ImGuiWrapper.h>
#include <algorithm>
#include <cmath>

void IScene::DefaultPreDraw() {
	auto display = commonData_->display.get();
	auto window = commonData_->window.get();

	directContext_->SetRenderTarget(display);
}

void IScene::DefaultPostDraw() {
	auto display = commonData_->display.get();
	auto window = commonData_->window.get();

	display->ToTexture(directContext_);
	if (initialized_) {
		commonData_->transition.Draw(&pec_, display);
		display->ToTexture(directContext_);
	}

	display->DrawImGui();

#ifdef USE_IMGUI
	ImGuizmo::OriginalSetRect(display);
	DrawViewportImGui();

	// ComputeShaderの実行順・割り当て (ComputeGraph ウィンドウ)。選択モードを開始するのでResourceRegistryより先に呼ぶ
	SHEngine::ComputeGraphRegistry::DrawImGui();
	// GPUBuffer・テクスチャの一覧 (Resource / Value ウィンドウ)
	SHEngine::ResourceRegistry::DrawImGui();

	ImGui::Begin("System");
	float deltatime = engine_->GetDeltaTime();
	ImGui::Text("FPS: %.2f", 1.0f / deltatime);
	ImGui::End();
#endif

#ifndef USE_IMGUI
	if (initialized_) {
		// 縦横比を保ったまま中央に描き、余白は黒で塗る(レターボックス)。
		// 描いた矩形をDisplayに渡し、カーソル位置の変換に使う
		const auto [bufferWidth, bufferHeight] = window->GetBufferSize();
		const auto [textureWidth, textureHeight] = display->GetTextureData()->GetSize();
		const float scale = std::min(
			static_cast<float>(bufferWidth) / static_cast<float>(textureWidth),
			static_cast<float>(bufferHeight) / static_cast<float>(textureHeight));
		const Vector2 presentSize = {
			std::floor(static_cast<float>(textureWidth) * scale),
			std::floor(static_cast<float>(textureHeight) * scale)
		};
		const Vector2 presentPos = {
			std::floor((static_cast<float>(bufferWidth) - presentSize.x) * 0.5f),
			std::floor((static_cast<float>(bufferHeight) - presentSize.y) * 0.5f)
		};
		display->SetPresentRect(presentPos, presentSize);

		directContext_->SetRenderTarget(window, false, false);
		window->Clear(directContext_, { 0.0f, 0.0f, 0.0f, 1.0f });

		pec_.Begin(display);
		pec_.End(window, presentPos, presentSize);
	}
	directContext_->SetRenderTarget(window, false);
#else
	directContext_->SetRenderTarget(window);
#endif

	engine_->DrawImGui();
	window->ToPresent(directContext_);
}
