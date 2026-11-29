#include "BezierPathIO.h"
#include "../BezierEditorLog.h"
#include <Tool/Binary/BinaryManager.h>
#include <Tool/CurveEditor/Data/CurveAssetIO.h>
#include <algorithm>
#include <filesystem>

namespace fs = std::filesystem;

bool BezierPathIO::Load(BezierPath& outPath, const std::string& name) {
	const std::string path = GetRelativePath(name);
	BinaryManager bin;
	if (!bin.Boot(path)) {
		BezierEditorLog::Get()->error("Load failed (file not found or BinaryManager version mismatch): {}", path);
		return false;
	}
	if (!Read(bin, outPath)) {
		BezierEditorLog::Get()->error("Load failed (invalid data): {}", path);
		return false;
	}
	return true;
}

bool BezierPathIO::Save(const BezierPath& path, const std::string& name) {
	const std::string relativePath = GetRelativePath(name);
	if (!EnsureDirectory()) {
		return false;
	}
	BinaryManager bin;
	Write(bin, path);
	try {
		bin.Write(relativePath);
	} catch (const std::exception& e) {
		BezierEditorLog::Get()->error("Save failed: {} ({})", relativePath, e.what());
		return false;
	}
	return true;
}

bool BezierPathIO::Remove(const std::string& name) {
	const std::string path = GetDirectory() + name + kExtension;
	std::error_code ec;
	if (!fs::exists(path, ec)) {
		return true;
	}
	fs::remove(path, ec);
	if (ec) {
		BezierEditorLog::Get()->error("Failed to remove: {} ({})", path, ec.message());
		return false;
	}
	return true;
}

void BezierPathIO::Write(BinaryManager& bin, const BezierPath& path) {
	const uint32_t version = kFormatVersion;
	const uint32_t upMode = static_cast<uint32_t>(path.upMode);
	const uint32_t pointCount = static_cast<uint32_t>(path.points.size());

	bin.Register(kSignature);
	bin.Register(version);
	bin.Register(path.closed);
	bin.Register(upMode);
	bin.Register(pointCount);
	for (const BezierControlPoint& point : path.points) {
		const uint32_t handleMode = static_cast<uint32_t>(point.handleMode);
		bin.Register(point.position);
		bin.Register(point.inHandle);
		bin.Register(point.outHandle);
		bin.Register(point.roll);
		bin.Register(handleMode);
	}
}

bool BezierPathIO::Read(BinaryManager& bin, BezierPath& outPath) {
	std::string signature;
	if (!bin.Reverse(signature) || signature != kSignature) {
		BezierEditorLog::Get()->error("Read failed: signature mismatch (\"{}\")", signature);
		bin.Back();
		return false;
	}

	uint32_t version = 0;
	if (!bin.Reverse(version) || version == 0 || version > kFormatVersion) {
		BezierEditorLog::Get()->error("Read failed: unsupported format version {} (supported: 1-{})", version, kFormatVersion);
		return false;
	}

	BezierPath path;
	uint32_t upMode = 0;
	uint32_t pointCount = 0;
	bin.Reverse(path.closed);
	bin.Reverse(upMode);
	bin.Reverse(pointCount);
	if (bin.IsFailed()) {
		BezierEditorLog::Get()->error("Read failed: data is truncated");
		return false;
	}
	path.upMode = upMode < static_cast<uint32_t>(BezierUpMode::kCount) ? static_cast<BezierUpMode>(upMode) : BezierUpMode::kWorldUp;

	for (uint32_t i = 0; i < pointCount && !bin.IsFailed(); ++i) {
		BezierControlPoint point;
		uint32_t handleMode = 0;
		bin.Reverse(point.position);
		bin.Reverse(point.inHandle);
		bin.Reverse(point.outHandle);
		bin.Reverse(point.roll);
		bin.Reverse(handleMode);
		point.handleMode = handleMode < static_cast<uint32_t>(BezierHandleMode::kCount)
			? static_cast<BezierHandleMode>(handleMode) : BezierHandleMode::kAligned;
		path.points.push_back(point);
	}

	// version 2 以降で項目を追加した場合はここで if (version >= 2) { ... } として読む

	if (bin.IsFailed()) {
		BezierEditorLog::Get()->error("Read failed: data is truncated");
		return false;
	}

	path.UpdateAutoHandles();
	outPath = std::move(path);
	return true;
}

std::vector<std::string> BezierPathIO::ListItems() {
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
			BezierEditorLog::Get()->warn("Skipped a file whose name cannot be converted: {}", GetDirectory());
		}
	}
	std::sort(result.begin(), result.end());
	return result;
}

std::string BezierPathIO::SanitizeName(const std::string& name) {
	if (name.empty()) {
		return "NewPath";
	}
	return CurveAssetIO::SanitizeName(name);
}

std::string BezierPathIO::GetRelativePath(const std::string& name) {
	return kPathRoot + name + kExtension;
}

std::string BezierPathIO::GetDirectory() {
	return kBinaryRoot + kPathRoot;
}

bool BezierPathIO::EnsureDirectory() {
	std::error_code ec;
	fs::create_directories(GetDirectory(), ec);
	if (ec) {
		BezierEditorLog::Get()->error("Failed to create directory: {} ({})", GetDirectory(), ec.message());
	}
	return !ec;
}
