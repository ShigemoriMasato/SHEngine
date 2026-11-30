#include "IDisplay.h"
#include <DirectXTex/DirectXTex.h>
#include <Utility/ConvertString.h>
#include <algorithm>
#include <cctype>
#include <filesystem>
#include <mutex>
#include <unordered_map>
#include <vector>

namespace {
	// スクリーンショットの要求(Display -> 保存先パス)
	std::mutex screenshotMutex;
	std::unordered_map<const SHEngine::Screen::IDisplay*, std::vector<std::string>> screenshotRequests;

	Logger& GetScreenshotLogger() {
		static Logger logger = GetLogger("Engine");
		return logger;
	}

	std::string ToLower(std::string str) {
		std::transform(str.begin(), str.end(), str.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
		return str;
	}

	bool Is8bitRGBA(DXGI_FORMAT format) {
		switch (format) {
		case DXGI_FORMAT_R8G8B8A8_UNORM:
		case DXGI_FORMAT_R8G8B8A8_UNORM_SRGB:
		case DXGI_FORMAT_B8G8R8A8_UNORM:
		case DXGI_FORMAT_B8G8R8A8_UNORM_SRGB:
			return true;
		default:
			return false;
		}
	}

	// @brief アルファを不透明にする(RenderTargetのアルファが1とは限らないため)
	void FillOpaqueAlpha(const DirectX::Image& image) {
		for (size_t y = 0; y < image.height; ++y) {
			uint8_t* row = image.pixels + y * image.rowPitch;
			for (size_t x = 0; x < image.width; ++x) {
				row[x * 4 + 3] = 0xFF;
			}
		}
	}

	HRESULT SaveImage(const DirectX::Image& image, const std::filesystem::path& path) {
		std::string ext = ToLower(path.extension().string());
		std::wstring wpath = path.wstring();

		if (ext == ".dds") {
			return DirectX::SaveToDDSFile(image, DirectX::DDS_FLAGS_NONE, wpath.c_str());
		}
		if (ext == ".tga") {
			return DirectX::SaveToTGAFile(image, DirectX::TGA_FLAGS_NONE, wpath.c_str());
		}

		DirectX::WICCodecs codec = DirectX::WIC_CODEC_PNG;
		if (ext == ".jpg" || ext == ".jpeg") {
			codec = DirectX::WIC_CODEC_JPEG;
		} else if (ext == ".bmp") {
			codec = DirectX::WIC_CODEC_BMP;
		}
		return DirectX::SaveToWICFile(image, DirectX::WIC_FLAGS_NONE, DirectX::GetWICCodec(codec), wpath.c_str());
	}

	// @brief 1つのDisplayを撮影して、指定されたパスすべてに保存する
	void CaptureAndSave(ID3D12CommandQueue* queue, SHEngine::TextureData* texture, const std::vector<std::string>& paths) {
		auto& logger = GetScreenshotLogger();

		ID3D12Resource* resource = texture ? texture->GetResource() : nullptr;
		if (!resource) {
			logger->warn("Screenshot skipped: texture is null");
			return;
		}

		// GPUから読み戻す(内部でコピーとFence待ちまで行う)。撮影前後のステートは記録上の現在のステート
		D3D12_RESOURCE_STATES state = texture->GetCurrentState();
		DirectX::ScratchImage captured;
		HRESULT hr = DirectX::CaptureTexture(queue, resource, false, captured, state, state);
		if (FAILED(hr)) {
			logger->warn("Failed to capture screenshot. hr: {:08X}", static_cast<uint32_t>(hr));
			return;
		}

		// 8bitのRGBA以外(HDRなど)は8bitに変換してから保存する
		DirectX::ScratchImage converted;
		const DirectX::Image* image = captured.GetImage(0, 0, 0);
		if (image && !Is8bitRGBA(image->format)) {
			hr = DirectX::Convert(*image, DXGI_FORMAT_R8G8B8A8_UNORM, DirectX::TEX_FILTER_DEFAULT, DirectX::TEX_THRESHOLD_DEFAULT, converted);
			if (FAILED(hr)) {
				logger->warn("Failed to convert screenshot format. hr: {:08X}", static_cast<uint32_t>(hr));
				return;
			}
			image = converted.GetImage(0, 0, 0);
		}
		if (!image) {
			logger->warn("Failed to capture screenshot: image is empty");
			return;
		}
		FillOpaqueAlpha(*image);

		for (const std::string& filePath : paths) {
			std::filesystem::path path = ConvertString(filePath);
			if (!path.has_extension()) {
				path += L".png";
			}
			if (path.has_parent_path()) {
				std::error_code ec;
				std::filesystem::create_directories(path.parent_path(), ec);
			}

			hr = SaveImage(*image, path);
			if (FAILED(hr)) {
				logger->warn("Failed to save screenshot: {} hr: {:08X}", filePath, static_cast<uint32_t>(hr));
			} else {
				logger->info("Saved screenshot: {}", filePath);
			}
		}
	}
}

SHEngine::Screen::IDisplay::~IDisplay() {
	// 撮影前に破棄された場合は要求を捨てる
	std::lock_guard lock(screenshotMutex);
	screenshotRequests.erase(this);
}

void SHEngine::Screen::IDisplay::RequestScreenshot(const std::string& filePath) {
	std::lock_guard lock(screenshotMutex);
	static const std::string basePath = "Screenshot/";
	screenshotRequests[this].push_back(basePath + filePath);
}

bool SHEngine::Screen::IDisplay::HasScreenshotRequest() const {
	std::lock_guard lock(screenshotMutex);
	return screenshotRequests.contains(this);
}

void SHEngine::Screen::IDisplay::ExecuteScreenshots(ID3D12CommandQueue* queue) {
	std::unordered_map<const IDisplay*, std::vector<std::string>> requests;
	{
		std::lock_guard lock(screenshotMutex);
		if (screenshotRequests.empty()) {
			return;
		}
		requests.swap(screenshotRequests);
	}

	if (!queue) {
		GetScreenshotLogger()->warn("Screenshot skipped: queue is null");
		return;
	}

	for (auto& [display, paths] : requests) {
		CaptureAndSave(queue, display->GetTextureData(), paths);
	}
}

void SHEngine::Screen::IDisplay::SetViewportInPrivate(DCC* dcc, Vector2 min, Vector2 size) {
	auto cmdList = dcc->GetCommandList();

	//ViewPortとScissorRectの設定
	D3D12_VIEWPORT viewPort{};
	viewPort.TopLeftX = min.x;
	viewPort.TopLeftY = min.y;
	viewPort.Width = size.x;
	viewPort.Height = size.y;
	viewPort.MinDepth = 0.0f;
	viewPort.MaxDepth = 1.0f;

	cmdList->RSSetViewports(1, &viewPort);

	D3D12_RECT scissorRect{};
	scissorRect.left = static_cast<LONG>(min.x);
	scissorRect.top = static_cast<LONG>(min.y);
	scissorRect.right = static_cast<LONG>(size.x + min.x);
	scissorRect.bottom = static_cast<LONG>(size.y + min.y);

	cmdList->RSSetScissorRects(1, &scissorRect);
}
