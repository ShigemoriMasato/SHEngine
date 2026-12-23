#include "SoundCueAssetIO.h"
#include "../SoundCueEditorLog.h"
#include <Tool/Binary/BinaryManager.h>
#include <algorithm>
#include <filesystem>

namespace fs = std::filesystem;

bool SoundCueAssetIO::Load(SoundCueAsset& outAsset, const std::string& categoryName, const std::string& itemName) {
	const std::string path = GetRelativePath(categoryName, itemName);
	BinaryManager bin;
	if (!bin.Boot(path)) {
		SoundCueEditorLog::Get()->error("Load failed (file not found or BinaryManager version mismatch): {}", path);
		return false;
	}
	if (!Read(bin, outAsset)) {
		SoundCueEditorLog::Get()->error("Load failed (invalid data): {}", path);
		return false;
	}
	SoundCueEditorLog::Get()->debug("Loaded: {} (cues: {})", path, outAsset.GetCues().size());
	return true;
}

bool SoundCueAssetIO::Save(const SoundCueAsset& asset, const std::string& categoryName, const std::string& itemName) {
	const std::string path = GetRelativePath(categoryName, itemName);
	if (!EnsureDirectory(categoryName)) {
		return false;
	}
	BinaryManager bin;
	Write(bin, asset);
	try {
		bin.Write(path);
	} catch (const std::exception& e) {
		SoundCueEditorLog::Get()->error("Save failed: {} ({})", path, e.what());
		return false;
	}
	return true;
}

void SoundCueAssetIO::Write(BinaryManager& bin, const SoundCueAsset& asset) {
	const uint32_t version = kFormatVersion;
	const uint32_t cueCount = static_cast<uint32_t>(asset.GetCues().size());

	bin.Register(kSignature);
	bin.Register(version);
	bin.Register(asset.duration);
	bin.Register(cueCount);
	for (const SoundCue& cue : asset.GetCues()) {
		bin.Register(cue.time);
		bin.Register(cue.soundPath);
		bin.Register(cue.volume);
		bin.Register(cue.pitch);
	}
}

bool SoundCueAssetIO::Read(BinaryManager& bin, SoundCueAsset& outAsset) {
	std::string signature;
	if (!bin.Reverse(signature) || signature != kSignature) {
		SoundCueEditorLog::Get()->error("Read failed: signature mismatch (\"{}\")", signature);
		bin.Back();
		return false;
	}

	uint32_t version = 0;
	if (!bin.Reverse(version) || version == 0 || version > kFormatVersion) {
		SoundCueEditorLog::Get()->error("Read failed: unsupported format version {} (supported: 1-{})", version, kFormatVersion);
		return false;
	}

	SoundCueAsset asset;
	uint32_t cueCount = 0;
	bin.Reverse(asset.duration);
	bin.Reverse(cueCount);
	for (uint32_t i = 0; i < cueCount && !bin.IsFailed(); ++i) {
		SoundCue cue;
		bin.Reverse(cue.time);
		bin.Reverse(cue.soundPath);
		bin.Reverse(cue.volume);
		bin.Reverse(cue.pitch);
		asset.AddCue(cue);
	}

	// version 2 以降で項目を追加した場合は、ここで if (version >= 2) { ... } として読む

	if (bin.IsFailed()) {
		SoundCueEditorLog::Get()->error("Read failed: data is truncated");
		return false;
	}

	asset.Sort();
	outAsset = std::move(asset);
	return true;
}

std::vector<std::string> SoundCueAssetIO::ListItems(const std::string& categoryName) {
	std::vector<std::string> result;
	std::error_code ec;
	const fs::path dir(GetDirectory(categoryName));
	if (!fs::is_directory(dir, ec)) {
		return result;
	}
	for (const auto& entry : fs::directory_iterator(dir, ec)) {
		if (!entry.is_regular_file(ec)) continue;
		try {
			if (entry.path().extension().string() != kExtension) continue;
			result.push_back(entry.path().stem().string());
		} catch (const std::exception&) {
			// 今のコードページで表せないファイル名は飛ばす
			SoundCueEditorLog::Get()->warn("Skipped a file whose name cannot be converted: {}", GetDirectory(categoryName));
		}
	}
	std::sort(result.begin(), result.end());
	return result;
}

std::string SoundCueAssetIO::GetRelativePath(const std::string& categoryName, const std::string& itemName) {
	return kRoot + categoryName + "/" + itemName + kExtension;
}

std::string SoundCueAssetIO::GetDirectory(const std::string& categoryName) {
	return kBinaryRoot + kRoot + categoryName + "/";
}

bool SoundCueAssetIO::EnsureDirectory(const std::string& categoryName) {
	std::error_code ec;
	fs::create_directories(GetDirectory(categoryName), ec);
	if (ec) {
		SoundCueEditorLog::Get()->error("Failed to create directory: {} ({})", GetDirectory(categoryName), ec.message());
	}
	return !ec;
}
