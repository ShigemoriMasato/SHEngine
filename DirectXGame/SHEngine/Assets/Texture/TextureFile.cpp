#include "TextureFile.h"
#include <Tool/AssetFile/AssetFile.h>
#include <Tool/Logger/Logger.h>
#include <Utility/ConvertString.h>

#include <utility>

namespace {

	const std::string kOriginalRoot = "Assets/";

	bool IsDDS(const std::string& path) {
		return path.ends_with(".dds") || path.ends_with(".CubeTexture");
	}

	// @brief BC7に圧縮する。できなければ圧縮せずに使う
	void Compress(const std::string& path, DirectX::ScratchImage& image) {
		Logger logger = GetLogger("Engine");
		logger->info("Compressing texture: {} width: {}, height: {}", path, image.GetMetadata().width, image.GetMetadata().height);

		DirectX::ScratchImage compressed;
		const HRESULT hr = DirectX::Compress(image.GetImages(), image.GetImageCount(), image.GetMetadata(),
			DXGI_FORMAT_BC7_UNORM_SRGB, DirectX::TEX_COMPRESS_DEFAULT | DirectX::TEX_COMPRESS_BC7_QUICK,
			DirectX::TEX_THRESHOLD_DEFAULT, compressed);
		if (FAILED(hr)) {
			logger->warn("Failed to compress texture: {}", path);
			return;
		}
		image = std::move(compressed);
	}

	// @brief 原本をDDSにして保存する
	bool Convert(const std::string& originalPath, std::filesystem::file_time_type originalTime, std::vector<uint8_t>& dds) {
		const std::wstring path = ConvertString(originalPath);

		DirectX::ScratchImage image;
		HRESULT hr = S_OK;
		if (IsDDS(originalPath)) {
			hr = DirectX::LoadFromDDSFile(path.c_str(), DirectX::DDS_FLAGS_NONE, nullptr, image);
		} else {
			hr = DirectX::LoadFromWICFile(path.c_str(), DirectX::WIC_FLAGS_FORCE_SRGB, nullptr, image);
			if (SUCCEEDED(hr)) {
				Compress(originalPath, image);
			}
		}

		DirectX::Blob blob;
		if (SUCCEEDED(hr)) {
			hr = DirectX::SaveToDDSMemory(image.GetImages(), image.GetImageCount(), image.GetMetadata(), DirectX::DDS_FLAGS_NONE, blob);
		}
		if (FAILED(hr)) {
			GetLogger("Engine")->error("TextureFile: Failed to convert \"{}\" (hr = {:#x})", originalPath, static_cast<uint32_t>(hr));
			return false;
		}

		const uint8_t* bytes = static_cast<const uint8_t*>(blob.GetConstBufferPointer());
		dds.assign(bytes, bytes + blob.GetBufferSize());
		SHEngine::AssetFile::SaveEncoded(SHEngine::AssetFile::ToEncodedPath(originalPath), dds, originalTime);
		return true;
	}

	bool CreateImage(const std::vector<uint8_t>& dds, DirectX::ScratchImage& out) {
		DirectX::ScratchImage image;
		if (FAILED(DirectX::LoadFromDDSMemory(dds.data(), dds.size(), DirectX::DDS_FLAGS_NONE, nullptr, image))) {
			return false;
		}
		// ミップマップの作成(ミップを持たない場合、または圧縮済みの場合は不要)
		if (image.GetMetadata().mipLevels > 1 && !DirectX::IsCompressed(image.GetMetadata().format)) {
			return SUCCEEDED(DirectX::GenerateMipMaps(image.GetImages(), image.GetImageCount(), image.GetMetadata(),
				DirectX::TEX_FILTER_SRGB, 0, out));
		}
		out = std::move(image);
		return true;
	}

} // namespace

namespace SHEngine::TextureFile {

	bool Load(const std::string& filePath, DirectX::ScratchImage& out) {
		const std::string originalPath = kOriginalRoot + filePath;
		const std::string encodedPath = AssetFile::ToEncodedPath(originalPath);
		const auto originalTime = AssetFile::GetLastWriteTime(originalPath);

		std::vector<uint8_t> dds;
		if (!originalTime || AssetFile::IsUpToDate(encodedPath, *originalTime)) {
			if (AssetFile::LoadEncoded(encodedPath, dds) && CreateImage(dds, out)) {
				return true;
			}
		}
		return originalTime && Convert(originalPath, *originalTime, dds) && CreateImage(dds, out);
	}

	void UpdateAll() {
		static const std::vector<std::string> kExtensions = { ".png", ".jpg", ".jpeg", ".bmp", ".dds", ".cubetexture" };
		for (const char* directory : { "Assets/.EngineResource", "Assets/Model", "Assets/Texture" }) {
			for (const std::string& path : AssetFile::Search(directory, kExtensions)) {
				const auto time = AssetFile::GetLastWriteTime(path);
				std::vector<uint8_t> dds;
				if (time && !AssetFile::IsUpToDate(AssetFile::ToEncodedPath(path), *time)) {
					Convert(path, *time, dds);
				}
			}
		}
	}

	std::vector<std::string> SearchPaths() {
		std::vector<std::string> result;
		for (const std::string& path : AssetFile::Search("Assets/Texture", { ".png" })) {
			result.push_back(path.substr(kOriginalRoot.size()));
		}
		const std::string encodedRoot = "Compiled/";
		const std::string encodedExtension = ".dat";
		for (const std::string& path : AssetFile::Search("Compiled/Texture", { ".png.dat" })) {
			AssetFile::AddUnique(result, path.substr(encodedRoot.size(), path.size() - encodedRoot.size() - encodedExtension.size()));
		}
		return result;
	}

} // namespace SHEngine::TextureFile
