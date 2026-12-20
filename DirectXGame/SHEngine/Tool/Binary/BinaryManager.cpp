#include "BinaryManager.h"
#include <filesystem>
#include <fstream>
#include <ostream>

namespace fs = std::filesystem;

void BinaryManager::Write(const std::string& fileName) {
	if (!WritePath(basePath_ + fileName)) {
		throw std::runtime_error("Failed to write file: " + basePath_ + fileName);
	}
}

bool BinaryManager::WritePath(const fs::path& path) {
	std::ofstream file(path, std::ios::binary);

	if (!file) {
		std::error_code error;
		fs::create_directories(path.parent_path(), error); // ディレクトリが存在しない場合は作成
		file.clear();
		file.open(path, std::ios::binary); // 再度ファイルを開く

		if (!file) {
			// 作成に失敗している状態。
			return false;
		}
	}

	file.write(reinterpret_cast<const char*>(&version_), sizeof(version_)); // バージョンを書き込む
	file.write(outputBuffer_.data(), outputBuffer_.size());

	file.close();

	// 書き込み後はバッファをクリア
	outputBuffer_.clear();
	return static_cast<bool>(file);
}

bool BinaryManager::Boot(const std::string& fileName) {
	return BootPath(basePath_ + fileName);
}

bool BinaryManager::BootPath(const fs::path& path) {
	std::ifstream file(path, std::ios::binary);
	if (!file.is_open()) {
		return false;
	}

	const auto fileSize = fs::file_size(path);
	// バージョンすら入っていないファイルは読まない
	if (fileSize < sizeof(version_)) {
		return false;
	}
	inputBuffer_.resize(static_cast<size_t>(fileSize));
	file.read(inputBuffer_.data(), fileSize);

	uint8_t fileVersion;
	std::memcpy(&fileVersion, inputBuffer_.data(), sizeof(fileVersion));

	//Versionが違う場合は読み込まない
	if (fileVersion != version) {
		inputBuffer_.clear();
		return false;
	}

	inputBuffer_.erase(0, sizeof(fileVersion)); // バージョンを読み取った後、バッファから削除
	readIndex_ = 0; // 読み取りインデックスをリセット
	prevReadIndex_ = 0;
	failed_ = false;

	return true;
}

void BinaryManager::BootRawData(const std::string& rawData) {
	inputBuffer_ = rawData;
	readIndex_ = 0; // 読み取りインデックスをリセット
	prevReadIndex_ = 0;
	failed_ = false;
}
