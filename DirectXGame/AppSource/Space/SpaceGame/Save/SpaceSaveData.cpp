#include "SpaceSaveData.h"
#include <Tool/Binary/BinaryManager.h>
#include <Tool/Binary/ConfigFile.h>
#include <cmath>
#include <filesystem>
#include <system_error>
#include <utility>

namespace {
	const std::filesystem::path kPath = "Compiled/SaveData/Space.bin";
	const std::filesystem::path kTemporaryPath = "Compiled/SaveData/Space.bin.tmp";
	const std::filesystem::path kOptionPath = "Compiled/SaveData/Option.bin";
	constexpr uint32_t kMaxGimmickCount = 1024;
}

bool SpaceSaveData::Save() const {
	BinaryManager file;
	file.Register(kVersion);
	file.Register(playerPosition);
	file.Register(cameraYaw);
	file.Register(cameraPitch);
	file.Register(static_cast<uint32_t>(gimmicks.size()));
	for (const auto& [name, state] : gimmicks) {
		file.Register(name);
		file.Register(state);
	}

	// 別のファイルに書き終えてから置き換える
	if (!file.WritePath(kTemporaryPath)) {
		return false;
	}
	std::error_code error;
	std::filesystem::rename(kTemporaryPath, kPath, error);
	return !error;
}

bool SpaceSaveData::Load() {
	BinaryManager file;
	uint32_t version = 0;
	if (!file.BootPath(kPath) || !ConfigFile::ReadVersion(file, 1, kVersion, version)) {
		return false;
	}

	SpaceSaveData loaded;
	file.Reverse(loaded.playerPosition);
	file.Reverse(loaded.cameraYaw);
	file.Reverse(loaded.cameraPitch);
	uint32_t count = 0;
	file.Reverse(count);
	if (file.IsFailed() || count > kMaxGimmickCount) {
		return false;
	}
	for (uint32_t i = 0; i < count; ++i) {
		std::string name;
		std::string state;
		file.Reverse(name);
		file.Reverse(state);
		loaded.gimmicks[name] = std::move(state);
	}
	if (file.IsFailed() || !file.IsEnd()) {
		return false;
	}

	const Vector3& position = loaded.playerPosition;
	if (!std::isfinite(position.x) || !std::isfinite(position.y) || !std::isfinite(position.z)
		|| !std::isfinite(loaded.cameraYaw) || !std::isfinite(loaded.cameraPitch)) {
		return false;
	}
	*this = std::move(loaded);
	return true;
}

bool SpaceSaveData::Exists() {
	std::error_code error;
	return std::filesystem::exists(kPath, error);
}

void SpaceSaveData::Delete() {
	std::error_code error;
	std::filesystem::remove(kPath, error);
}

bool SpaceSaveOption::LoadAutoSave() {
	BinaryManager file;
	bool enabled = true;
	if (!file.BootPath(kOptionPath) || !file.Reverse(enabled)) {
		return true;
	}
	return enabled;
}

void SpaceSaveOption::SaveAutoSave(bool enabled) {
	BinaryManager file;
	file.Register(enabled);
	file.WritePath(kOptionPath);
}
