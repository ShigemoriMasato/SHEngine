#include "AssetFile.h"
#include "AssetCodec.h"
#include <Tool/Binary/BinaryManager.h>
#include <Tool/Logger/Logger.h>
#include <Utility/ConvertString.h>

#include <algorithm>
#include <filesystem>
#include <fstream>

namespace fs = std::filesystem;

namespace {

	const fs::path kOriginalRoot = "Assets";
	const fs::path kEncodedRoot = "Compiled";

	// @brief 原本を、そのままのバイト列として読む
	bool ReadBytes(const fs::path& path, std::vector<uint8_t>& out) {
		std::ifstream file(path, std::ios::binary | std::ios::ate);
		if (!file) {
			return false;
		}
		out.resize(static_cast<size_t>(file.tellg()));
		file.seekg(0);
		file.read(reinterpret_cast<char*>(out.data()), static_cast<std::streamsize>(out.size()));
		return static_cast<bool>(file);
	}

	// @brief 変換済みファイル(BinaryManagerの形式)から、AssetCodecで変換したデータを読む
	bool ReadEncoded(const fs::path& path, std::vector<uint8_t>& out) {
		BinaryManager file;
		return file.BootPath(path) && file.Reverse(out);
	}

	bool WriteEncoded(const fs::path& path, const std::vector<uint8_t>& encoded) {
		BinaryManager file;
		file.Register(encoded);
		return file.WritePath(path);
	}

	// @brief Assets/以下のパスから、変換済みファイルのパスを作る
	fs::path GetEncodedPath(const fs::path& originalPath) {
		fs::path path = kEncodedRoot / originalPath.lexically_relative(kOriginalRoot);
		path += ".dat";
		return path;
	}

	std::string ToLower(std::string text) {
		std::transform(text.begin(), text.end(), text.begin(),
			[](char c) { return c >= 'A' && c <= 'Z' ? static_cast<char>(c - 'A' + 'a') : c; });
		return text;
	}

} // namespace

namespace SHEngine::AssetFile {

	bool Load(const std::string& filePath, std::vector<uint8_t>& out) {
		const fs::path path = ConvertString(filePath);
		if (ReadBytes(path, out)) {
			return true;
		}
		std::vector<uint8_t> encoded;
		return ReadEncoded(GetEncodedPath(path), encoded) && AssetCodec::Decode(encoded, out);
	}

	void UpdateEncoded(const std::string& directory, const std::vector<std::string>& extensions) {
		Logger logger = GetLogger("Engine");
		for (const std::string& originalPath : Search(directory, extensions)) {
			const fs::path path = ConvertString(originalPath);
			std::vector<uint8_t> original;
			if (!ReadBytes(path, original)) {
				continue;
			}

			// 更新日時はGitやDriveの同期で変わるので、中身で比べる
			const fs::path encodedPath = GetEncodedPath(path);
			std::vector<uint8_t> encoded;
			if (ReadEncoded(encodedPath, encoded) && AssetCodec::IsEncodedFrom(encoded, original)) {
				continue;
			}

			const std::string name = ConvertString(encodedPath.generic_wstring());
			if (WriteEncoded(encodedPath, AssetCodec::Encode(original))) {
				logger->info("AssetFile: Updated \"{}\"", name);
			} else {
				logger->error("AssetFile: Failed to write \"{}\"", name);
			}
		}
	}

	std::string ToEncodedPath(const std::string& originalPath) {
		return ConvertString(GetEncodedPath(ConvertString(originalPath)).generic_wstring());
	}

	std::optional<fs::file_time_type> GetLastWriteTime(const std::string& path) {
		std::error_code error;
		const fs::file_time_type time = fs::last_write_time(ConvertString(path), error);
		return error ? std::nullopt : std::optional(time);
	}

	bool IsUpToDate(const std::string& encodedPath, fs::file_time_type originalTime) {
		return GetLastWriteTime(encodedPath) == originalTime;
	}

	bool SaveEncoded(const std::string& encodedPath, const std::vector<uint8_t>& data, fs::file_time_type originalTime) {
		Logger logger = GetLogger("Engine");
		const fs::path path = ConvertString(encodedPath);
		if (!WriteEncoded(path, AssetCodec::Encode(data))) {
			logger->error("AssetFile: Failed to write \"{}\"", encodedPath);
			return false;
		}
		std::error_code error;
		fs::last_write_time(path, originalTime, error);
		logger->info("AssetFile: Updated \"{}\"", encodedPath);
		return true;
	}

	bool LoadEncoded(const std::string& encodedPath, std::vector<uint8_t>& out) {
		std::vector<uint8_t> encoded;
		return ReadEncoded(ConvertString(encodedPath), encoded) && AssetCodec::Decode(encoded, out);
	}

	std::vector<std::string> Search(const std::string& directory, const std::vector<std::string>& suffixes) {
		std::vector<std::string> result;
		std::error_code error;
		fs::recursive_directory_iterator it(fs::path(ConvertString(directory)), error);
		for (; !error && it != fs::recursive_directory_iterator(); it.increment(error)) {
			std::error_code statusError;
			if (!it->is_regular_file(statusError)) {
				continue;
			}
			const std::string path = ConvertString(it->path().generic_wstring());
			const std::string lower = ToLower(path);
			if (std::any_of(suffixes.begin(), suffixes.end(), [&](const std::string& suffix) { return lower.ends_with(suffix); })) {
				result.push_back(path);
			}
		}
		std::sort(result.begin(), result.end());
		return result;
	}

	void AddUnique(std::vector<std::string>& names, const std::string& name) {
		const std::string lower = ToLower(name);
		if (std::none_of(names.begin(), names.end(), [&](const std::string& other) { return ToLower(other) == lower; })) {
			names.push_back(name);
		}
	}

} // namespace SHEngine::AssetFile
