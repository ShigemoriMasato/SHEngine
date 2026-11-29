#include "PathProfileIO.h"
#include "../PathProfileEditorLog.h"
#include <Tool/Binary/BinaryManager.h>
#include <algorithm>
#include <filesystem>

namespace fs = std::filesystem;

bool PathProfileIO::Load(PathProfile& outProfile, const std::string& name) {
	const std::string path = GetRelativePath(name);
	BinaryManager bin;
	if (!bin.Boot(path)) {
		PathProfileEditorLog::Get()->error("Load failed (file not found or BinaryManager version mismatch): {}", path);
		return false;
	}
	if (!Read(bin, outProfile)) {
		PathProfileEditorLog::Get()->error("Load failed (invalid data): {}", path);
		return false;
	}
	return true;
}

bool PathProfileIO::Save(const PathProfile& profile, const std::string& name) {
	const std::string relativePath = GetRelativePath(name);
	if (!EnsureDirectory()) {
		return false;
	}
	BinaryManager bin;
	Write(bin, profile);
	try {
		bin.Write(relativePath);
	} catch (const std::exception& e) {
		PathProfileEditorLog::Get()->error("Save failed: {} ({})", relativePath, e.what());
		return false;
	}
	return true;
}

bool PathProfileIO::Remove(const std::string& name) {
	const std::string path = GetDirectory() + name + kExtension;
	std::error_code ec;
	if (!fs::exists(path, ec)) {
		return true;
	}
	fs::remove(path, ec);
	if (ec) {
		PathProfileEditorLog::Get()->error("Failed to remove: {} ({})", path, ec.message());
		return false;
	}
	return true;
}

void PathProfileIO::Write(BinaryManager& bin, const PathProfile& profile) {
	const uint32_t version = kFormatVersion;
	const uint32_t partCount = static_cast<uint32_t>(profile.parts.size());

	bin.Register(kSignature);
	bin.Register(version);
	bin.Register(partCount);
	for (const PathPart& part : profile.parts) {
		const uint32_t type = static_cast<uint32_t>(part.type);
		bin.Register(part.name);
		bin.Register(type);
		bin.Register(part.enabled);

		bin.Register(part.range.begin);
		bin.Register(part.range.end);
		bin.Register(part.range.followLength);

		bin.Register(part.transform.offset);
		bin.Register(part.transform.rotation);
		bin.Register(part.transform.scale);

		bin.Register(part.particle.perMeter);
		bin.Register(part.particle.perInstance);
		bin.Register(part.particle.color);

		bin.Register(part.mask.texture);
		bin.Register(part.mask.channel);
		bin.Register(part.mask.threshold);
		bin.Register(part.mask.invert);
		bin.Register(part.mask.flipX);
		bin.Register(part.mask.flipY);

		bin.Register(part.model.model);

		bin.Register(part.periodic.interval);
		bin.Register(part.periodic.startOffset);
		bin.Register(part.periodic.bend);
	}
}

bool PathProfileIO::Read(BinaryManager& bin, PathProfile& outProfile) {
	std::string signature;
	if (!bin.Reverse(signature) || signature != kSignature) {
		PathProfileEditorLog::Get()->error("Read failed: signature mismatch (\"{}\")", signature);
		bin.Back();
		return false;
	}

	uint32_t version = 0;
	if (!bin.Reverse(version) || version == 0 || version > kFormatVersion) {
		PathProfileEditorLog::Get()->error("Read failed: unsupported format version {} (supported: 1-{})", version, kFormatVersion);
		return false;
	}

	PathProfile profile;
	uint32_t partCount = 0;
	bin.Reverse(partCount);
	for (uint32_t i = 0; i < partCount && !bin.IsFailed(); ++i) {
		PathPart part;
		uint32_t type = 0;
		bin.Reverse(part.name);
		bin.Reverse(type);
		bin.Reverse(part.enabled);

		bin.Reverse(part.range.begin);
		bin.Reverse(part.range.end);
		bin.Reverse(part.range.followLength);

		bin.Reverse(part.transform.offset);
		bin.Reverse(part.transform.rotation);
		bin.Reverse(part.transform.scale);

		bin.Reverse(part.particle.perMeter);
		bin.Reverse(part.particle.perInstance);
		bin.Reverse(part.particle.color);

		bin.Reverse(part.mask.texture);
		bin.Reverse(part.mask.channel);
		bin.Reverse(part.mask.threshold);
		bin.Reverse(part.mask.invert);
		bin.Reverse(part.mask.flipX);
		bin.Reverse(part.mask.flipY);

		bin.Reverse(part.model.model);

		bin.Reverse(part.periodic.interval);
		bin.Reverse(part.periodic.startOffset);
		bin.Reverse(part.periodic.bend);

		if (type >= static_cast<uint32_t>(PathPartType::kCount)) {
			PathProfileEditorLog::Get()->warn("Read: unknown part type {} (\"{}\") was skipped", type, part.name);
			continue;
		}
		part.type = static_cast<PathPartType>(type);
		profile.parts.push_back(std::move(part));
	}

	// version 2 以降で項目を追加した場合はここで if (version >= 2) { ... } として読む

	if (bin.IsFailed()) {
		PathProfileEditorLog::Get()->error("Read failed: data is truncated");
		return false;
	}

	outProfile = std::move(profile);
	return true;
}

std::vector<std::string> PathProfileIO::ListItems() {
	std::vector<std::string> result;
	std::error_code ec;
	const fs::path dir(GetDirectory());
	if (!fs::is_directory(dir, ec)) {
		return result;
	}
	for (const auto& entry : fs::directory_iterator(dir, ec)) {
		if (!entry.is_regular_file(ec)) continue;
		try {
			if (entry.path().extension().string() != kExtension) continue;
			result.push_back(entry.path().stem().string());
		} catch (const std::exception&) {
			// 現在のコードページで表せないファイル名は無視する
			PathProfileEditorLog::Get()->warn("Skipped a file whose name cannot be converted: {}", GetDirectory());
		}
	}
	std::sort(result.begin(), result.end());
	return result;
}

std::string PathProfileIO::GetRelativePath(const std::string& name) {
	return kProfileRoot + name + kExtension;
}

std::string PathProfileIO::GetDirectory() {
	return kBinaryRoot + kProfileRoot;
}

bool PathProfileIO::EnsureDirectory() {
	std::error_code ec;
	fs::create_directories(GetDirectory(), ec);
	if (ec) {
		PathProfileEditorLog::Get()->error("Failed to create directory: {} ({})", GetDirectory(), ec.message());
	}
	return !ec;
}
