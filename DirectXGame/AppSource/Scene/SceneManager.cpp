#include "SceneManager.h"
#include "InitializeScene.h"
void SceneManager::Initialize(SHEngine::Engine* engine) {
	engine_ = engine;
	commonData_ = std::make_unique<CommonData>();
	nextScene_ = std::make_unique<InitializeScene>();
	currentScene_ = nullptr;
}

void SceneManager::Update() {
	// ウィンドウのリサイズ。前フレームのコマンドは実行済みなので、GPUの完了を待ってからバックバッファを作り直す
	ResizeSwapChain();

	if (nextScene_) {
		//engine_->StopGPU();
		engine_->GetTextureManager()->ClearIntermediateResource();
		engine_->EditImGuiIni("imgui");
		nextScene_->Ready(engine_, commonData_.get());
		nextScene_->Initialize();
		currentScene_ = std::move(nextScene_);
	}

	ImGuizmo::OriginalSetRect(commonData_->display.get());

	if (currentScene_) {
		nextScene_ = currentScene_->Update();
		if (auto scene = commonData_->transition.Update(engine_->GetDeltaTime())) {
			nextScene_ = std::move(scene);
		}
	}
}

void SceneManager::Draw() {
	engine_->GetTextureManager()->UploadResources(engine_->GetDirectCommandContext()->GetCommandList());

	if (currentScene_) {
		currentScene_->Draw();
	}

	engine_->GetDirectCommandContext()->EndFrame();
	engine_->GetComputeCommandContext()->EndFrame();

	// スクショ要求が入っているDisplayを、全描画の実行後・Present前に撮影して保存する
	SHEngine::Screen::IDisplay::ExecuteScreenshots(engine_->GetDirectCommandContext()->GetCommandQueue());

	commonData_->window->Present();
}

void SceneManager::ResizeSwapChain() {
	auto window = commonData_->window.get();
	if (!window) {
		return;
	}

	int width = 0;
	int height = 0;
	if (!window->GetWindowsAPI()->ConsumeResizeRequest(width, height)) {
		return;
	}
	const auto [currentWidth, currentHeight] = window->GetBufferSize();
	if (width == currentWidth && height == currentHeight) {
		return;
	}

	// バックバッファを参照するコマンドがすべて終わるまで待つ(遅延解放キューも即時解放するので両方のキューを止める)
	engine_->GetDirectCommandContext()->StopGPU();
	engine_->GetComputeCommandContext()->StopGPU();

	window->Resize(width, height);
}

bool SceneManager::IsLoop() const {
	if (commonData_->shutDown_) {
		return false;
	}
	if (commonData_->window && commonData_->window->IsDestroy()) {
		return false;
	}
	return true;
}
