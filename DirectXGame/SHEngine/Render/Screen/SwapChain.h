#pragma once
#include "Display.h"
#include "WindowsAPI.h"
#include <Render/Command/DirectCommandContext.h>

namespace SHEngine::Screen {

	/// @brief ウィンドウに表示するための描画先(スワップチェーン)
	class SwapChain : public IDisplay {
	public:

		void Initialize(TextureManager* textureManager, DirectCommandContext* directContext, uint32_t clearColor, std::unique_ptr<WindowsAPI> window);

		/// @brief バックバッファを作り直す。今と同じサイズや0サイズなら何もしない
		/// @note GPUの処理がすべて終わっている状態で呼ぶこと(遅延解放キューもすべて即時解放する)
		/// @return リサイズしたら true
		bool Resize(int width, int height);

		/// @brief バックバッファのサイズ
		std::pair<int, int> GetBufferSize() const;

		/// @brief ViewPortを設定する
		void SetViewport(DCC* dcc, Vector2 min = { 0, 0 }, Vector2 size = { 0, 0 }) override;

		/// @brief 画面をClearColorで塗りつぶす
		void Clear(DCC* dcc) override;

		/// @brief 画面を指定した色で塗りつぶす(レターボックスの余白など)
		void Clear(DCC* dcc, const Vector4& color);

		/// @brief 描画後の処理（Present）
		void Present();

		/// @brief RenderTargetのBarrierを張る
		void ToRenderTarget(DCC* dcc) override;

		/// @brief 描画後の処理
		/// @param cmdObject コマンドオブジェト
		void ToPresent(DCC* dcc) override;

		/// @brief バリアをピクセルシェーダーで使用できるようにする
		/// @param cmdObject コマンドオブジェクト
		void ToTexture(DCC* dcc) override;

		/// @brief Vertex,Computeで使用できる状態にする
		void ToNonPixel(DCC* dcc) override { displays_[currentBufferIndex_]->ToNonPixel(dcc); }
		
		/// @brief テクスチャ情報を取得する
		TextureData* GetTextureData() const override { return displays_[currentBufferIndex_]->GetTextureData(); }

		/// @brief 深度テクスチャ情報を取得する
		TextureData* GetDepthTexture() const override { return displays_[currentBufferIndex_]->GetDepthTexture(); }

		/// @brief RTVのフォーマットを取得する
		DXGI_FORMAT GetRTVFormat() override { return DXGI_FORMAT_R8G8B8A8_UNORM_SRGB;  }

		// @brief RTVの数を取得する
		int GetRTVNum() { return 1; };

		// @brief RTVのCPUHandleを取得する。
		D3D12_CPU_DESCRIPTOR_HANDLE* GetRTVHandle() override { return displays_[currentBufferIndex_]->GetRTVHandle(); }

		// @brief DSVのCPUHandleを取得する。
		D3D12_CPU_DESCRIPTOR_HANDLE* GetDSVHandle() override { return displays_[currentBufferIndex_]->GetDSVHandle(); }

		// @brief ImGuiの描画
		void DrawImGui() {}

		Display* GetCurrentDisplay() { return displays_[swapChain_->GetCurrentBackBufferIndex()].get(); }

		WindowsAPI* GetWindowsAPI() const { return window_.get(); }

		bool IsDestroy() const { return window_->IsDestroy(); }

	private:

		Logger logger_;
		Microsoft::WRL::ComPtr<IDXGISwapChain4> swapChain_ = nullptr;
		std::vector<std::unique_ptr<Display>> displays_{};

		int currentBufferIndex_ = 0;	//現在のバッファのインデックス

		std::unique_ptr<WindowsAPI> window_ = nullptr;

		// リサイズ時の作り直し用
		TextureManager* textureManager_ = nullptr;
		uint32_t clearColor_ = 0;
		int bufferCount_ = 2;

		/// @brief バックバッファからDisplayを作る
		void CreateDisplays(int width, int height);
		/// @brief Displayと、そのRenderTexture・深度テクスチャを破棄する
		void ReleaseDisplays();
	};

}
