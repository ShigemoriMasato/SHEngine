#include "SwapChain.h"
#include <Utility/DirectUtilFuncs.h>
#include <Core/DeferredReleaseQueue.h>

void SHEngine::Screen::SwapChain::Initialize(TextureManager* textureManager, DirectCommandContext* directContext, uint32_t clearColor, std::unique_ptr<WindowsAPI> window) {
    logger_ = GetLogger("Engine");

    logger_->info("=== Start create SwapChain ===");

    HWND hwnd = window->GetHwnd();
    auto [width, height] = window->GetWindowSize();

	int bufferCount = std::max(2, device_->GetBufferCount());

    //スワップチェーンを生成する
    DXGI_SWAP_CHAIN_DESC1 swapChainDesc{};
    swapChainDesc.Width = width;	                        //ウィンドウ幅
    swapChainDesc.Height = height;	                        //ウィンドウ高さ
    swapChainDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;      	    //色の形式
    swapChainDesc.SampleDesc.Count = 1;	                            //マルチサンプルしない
    swapChainDesc.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;	//描画のターゲットとして利用する
    swapChainDesc.BufferCount = bufferCount;	//バッファの数
    swapChainDesc.SwapEffect = DXGI_SWAP_EFFECT_FLIP_DISCARD;   	//モニタに映したら捨てる

    auto commandQueue = directContext->GetCommandQueue();

    //コマンドキュー、ウィンドウハンドル、設定を渡して生成する
    HRESULT hr = device_->GetDxgiFactory()->CreateSwapChainForHwnd(
        commandQueue,		        		                                //コマンドキュー
        hwnd,			                                                    //ウィンドウハンドル
        &swapChainDesc,	        		                                    //設定
        nullptr,		    	    		                                //モニタの設定
        nullptr,			    		                                    //出力の設定
        reinterpret_cast<IDXGISwapChain1**>(swapChain_.GetAddressOf()));	//スワップチェーンのポインタ
    assert(SUCCEEDED(hr));

    logger_->info("Complete create SwapChain");

	textureManager_ = textureManager;
	clearColor_ = clearColor;
	bufferCount_ = bufferCount;

	CreateDisplays(width, height);

    logger_->info("SwapChain Info: Size: {}x{} ClearColor : {:08X}", width, height, clearColor);
    logger_->info("=== Complete create SwapChain ===");

	window_ = std::move(window);
}

bool SHEngine::Screen::SwapChain::Resize(int width, int height) {
	if (width <= 0 || height <= 0) {
		return false;
	}
	const auto [currentWidth, currentHeight] = GetBufferSize();
	if (width == currentWidth && height == currentHeight) {
		return false;
	}

	// バックバッファへの参照(RenderTexture)と深度テクスチャを破棄する。
	// GPUBufferの破棄は遅延解放キューに積まれるだけなので、ReleaseAllで即座に参照を手放す
	ReleaseDisplays();
	if (DeferredReleaseQueue* queue = DeferredReleaseQueue::Get()) {
		queue->ReleaseAll();
	}

	HRESULT hr = swapChain_->ResizeBuffers(0, static_cast<UINT>(width), static_cast<UINT>(height), DXGI_FORMAT_UNKNOWN, 0);
	if (FAILED(hr)) {
		logger_->error("SwapChain::Resize: ResizeBuffers failed. ({:08X}) Size: {}x{}", static_cast<uint32_t>(hr), width, height);
		assert(false && "SwapChain::Resize: ResizeBuffers failed");
		return false;
	}

	CreateDisplays(width, height);

	logger_->info("SwapChain resized. Size: {}x{}", width, height);
	return true;
}

std::pair<int, int> SHEngine::Screen::SwapChain::GetBufferSize() const {
	if (displays_.empty()) {
		return { 0, 0 };
	}
	auto size = displays_.front()->GetTextureData()->GetSize();
	return { static_cast<int>(size.first), static_cast<int>(size.second) };
}

void SHEngine::Screen::SwapChain::CreateDisplays(int width, int height) {
	ID3D12Resource* swapChainResources = nullptr;
	displays_.resize(bufferCount_);
	for (int i = 0; i < bufferCount_; i++) {
		//SwapChainからResourceを取得する(参照はRenderTextureがAttachして持つ)
		[[maybe_unused]] HRESULT hr = swapChain_->GetBuffer(i, IID_PPV_ARGS(&swapChainResources));
		assert(SUCCEEDED(hr));

		//Displayを初期化する
		displays_[i] = std::make_unique<Display>();
		displays_[i]->Initialize(width, height, "SwapChain_" + std::to_string(i));
		displays_[i]->CreateDepthTexture(textureManager_);
		displays_[i]->AddRenderTarget(textureManager_, swapChainResources, clearColor_);
	}

	currentBufferIndex_ = swapChain_->GetCurrentBackBufferIndex();
}

void SHEngine::Screen::SwapChain::ReleaseDisplays() {
	for (auto& display : displays_) {
		if (!display) {
			continue;
		}
		for (TextureData* texture : display->GetTextureAllData()) {
			textureManager_->DeleteTexture(texture);
		}
		if (TextureData* depth = display->GetDepthTexture()) {
			textureManager_->DeleteTexture(depth);
		}
	}
	displays_.clear();
}

void SHEngine::Screen::SwapChain::SetViewport(DCC* dcc, Vector2 min, Vector2 size) {
	// 既定はバックバッファのサイズ(ウィンドウサイズはリサイズ処理の前に先に変わることがある)
	if (size.x == 0 && size.y == 0) {
		auto [width, height] = GetBufferSize();
		size = { static_cast<float>(width), static_cast<float>(height) };
	}
	SetViewportInPrivate(dcc, min, size);
}

void SHEngine::Screen::SwapChain::Clear(DCC* dcc) {
	Clear(dcc, displays_[currentBufferIndex_]->GetTextureData()->GetClearColor());
}

void SHEngine::Screen::SwapChain::Clear(DCC* dcc, const Vector4& clearColor) {
	auto cmdList = dcc->GetCommandList();

    float color[4];
    color[0] = clearColor.x;
    color[1] = clearColor.y;
    color[2] = clearColor.z;
    color[3] = clearColor.w;
	cmdList->ClearRenderTargetView(*GetRTVHandle(), color, 0, nullptr);
}

void SHEngine::Screen::SwapChain::Present() {
	swapChain_->Present(1, 0);
    currentBufferIndex_ = swapChain_->GetCurrentBackBufferIndex();
}

void SHEngine::Screen::SwapChain::ToRenderTarget(DCC* dcc) {
	displays_[currentBufferIndex_]->ToRenderTarget(dcc);
}

void SHEngine::Screen::SwapChain::ToPresent(DCC* dcc) {
	displays_[currentBufferIndex_]->ToPresent(dcc);
}

void SHEngine::Screen::SwapChain::ToTexture(DCC* dcc) {
	displays_[currentBufferIndex_]->ToTexture(dcc);
}
