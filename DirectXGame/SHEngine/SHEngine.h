#pragma once
#include <Assets/Fonts/FontLoader.h>
#include <Assets/Model/ModelManager.h>
#include <Assets/Texture/TextureManager.h>
#include <Core/Command/CommandObject.h>
#include <Core/DXDevice.h>
#include <Core/ImGuiWrapper.h>
#include <Input/Input.h>
#include <Render/Screen/SwapChain.h>
#include <Render/Screen/WindowsAPI.h>
#include <Tool/FPS/FPSObserver.h>
#include <Render/PSO/PSOEditor.h>
#include <Render/PSO/ShelfManager.h>
#include <Compute/PSO/CSPSOManager.h>
#include <Render/PSO/PSOManagerForMS.h>
#include <Assets/Audio/AudioEngine.h>
#include <Assets/Audio/Sound.h>
#include <Core/FrameCounter.h>
#include <Render/Command/DirectCommandContext.h>
#include <Compute/ComputeCommandContext.h>
#include <Utility/DirectUtilFuncs.h>

namespace SHEngine {

	/// @brief エンジン本体。デバイス・コマンド・各種マネージャを生成して持つ
	class Engine {
	public:
		~Engine();

		void Initialize(HINSTANCE hInstance);

		// エンジン側の終了命令
		bool IsLoop();

		// Inputとコマンドの更新
		void BeginFrame();
		// コマンドのクローズ
		void PostDraw();

		/// @brief 描画・Computeの両方のGPU処理が終わるまで待つ
		void StopGPU() {
			directCmdContext_->StopGPU();
			computeCmdContext_->StopGPU();
		}

		// ImGuiの有効化
		void ImGuiActivate(Screen::WindowsAPI* window);

		// ImGuiのconfigを記したファイルの変更
		void EditImGuiIni(std::string fileName);

		// ImGuiの描画
		void DrawImGui();

	public: // Getter
		TextureManager* GetTextureManager() const { return textureManager_.get(); }
		FontLoader* GetFontLoader() const { return fontLoader_.get(); }
		ModelManager* GetModelManager() const { return modelManager_.get(); }
		AudioEngine* GetAudioEngine() const { return audioEngine_.get(); }
		DirectCommandContext* GetDirectCommandContext() const { return directCmdContext_.get(); }
		ComputeCommandContext* GetComputeCommandContext() const { return computeCmdContext_.get(); }
		Input* GetInput() const { return input_.get(); }
		FPSObserver* GetFPSObserver() const { return fpsObserver_.get(); }
		float GetDeltaTime() const { return fpsObserver_->GetDeltatime(); }

		HINSTANCE GetHInstance() const { return hInstance_; }

	private: // Engine内で完結するクラス
		D3DResourceLeakChecker resourceLeakChecker_;

		std::unique_ptr<DXDevice> device_;
		std::unique_ptr<ImGuiWrapper> imGuiWrapper_;
		std::unique_ptr<PSO::Editor> psoEditor_;
		std::unique_ptr<PSO::ShelfManager> shelfManager_;
		std::unique_ptr<PSO::CSPSOManager> csPsoManager_;
		std::unique_ptr<PSO::ManagerMSType> psoManagerForMS_;

	private: // Engine外部からアクセスするクラス
		std::unique_ptr<TextureManager> textureManager_;
		std::unique_ptr<FontLoader> fontLoader_;
		std::unique_ptr<ModelManager> modelManager_;
		std::unique_ptr<AudioEngine> audioEngine_;
		std::unique_ptr<DirectCommandContext> directCmdContext_;
		std::unique_ptr<ComputeCommandContext> computeCmdContext_;

		std::unique_ptr<Input> input_;
		std::unique_ptr<FPSObserver> fpsObserver_;

		std::string imguiIniFilePath_ = "Assets/ImGui/imgui.ini";

	private: // その他系
		HINSTANCE hInstance_;
		MSG msg_{};
		bool imguiDrew_ = true;
		FrameCounter frameCounter_;
		Logger logger_;
	};

} // namespace SHEngine
