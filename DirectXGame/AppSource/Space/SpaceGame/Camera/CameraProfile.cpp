#include "CameraProfile.h"
#include <Space/SpaceGame/Common/ConfigFile.h>
#include <Tool/Binary/BinaryManager.h>
#include <algorithm>
#include <cmath>
#include <exception>
#include <imgui/imgui.h>

namespace {

	struct EaseChoice {
		EaseType type;
		const char* label;
	};

	// カメラ補完でよく使うものだけをImGuiに出す
	// (ファイル上は EaseType の値をそのまま保存するので、ここに無い値も読み書きはできる)
	constexpr EaseChoice kEaseChoices[] = {
		{ EaseType::Linear, "Linear" },
		{ EaseType::EaseInQuad, "InQuad" },
		{ EaseType::EaseOutQuad, "OutQuad" },
		{ EaseType::EaseInOutQuad, "InOutQuad" },
		{ EaseType::EaseInCubic, "InCubic" },
		{ EaseType::EaseOutCubic, "OutCubic" },
		{ EaseType::EaseInOutCubic, "InOutCubic" },
		{ EaseType::EaseInSine, "InSine" },
		{ EaseType::EaseOutSine, "OutSine" },
		{ EaseType::EaseInOutSine, "InOutSine" },
		{ EaseType::EaseOutExpo, "OutExpo" },
		{ EaseType::EaseInOutExpo, "InOutExpo" },
		{ EaseType::EaseOutBack, "OutBack" },
		{ EaseType::EaseInOutBack, "InOutBack" },
	};

	const char* GetEaseLabel(EaseType type) {
		for (const EaseChoice& choice : kEaseChoices) {
			if (choice.type == type) {
				return choice.label;
			}
		}
		return "(Other)";
	}

	constexpr uint32_t kLastEaseType = static_cast<uint32_t>(EaseType::EaseOutInBounce);
}

// ================================================================
// CameraProfile
// ================================================================

void CameraProfile::Save(BinaryManager& manager) const {
	manager.Register(name);
	manager.Register(distance);
	manager.Register(fovY);
	manager.Register(focusOffset);
	manager.Register(followSharpness);
	manager.Register(minPitch);
	manager.Register(maxPitch);
	manager.Register(overridePitch);
	manager.Register(pitch);
	manager.Register(blendEnabled);
	manager.Register(blendDuration);
	manager.Register(static_cast<uint32_t>(easing));
}

bool CameraProfile::Load(BinaryManager& manager) {
	uint32_t easingValue = 0;
	manager.Reverse(name);
	manager.Reverse(distance);
	manager.Reverse(fovY);
	manager.Reverse(focusOffset);
	manager.Reverse(followSharpness);
	manager.Reverse(minPitch);
	manager.Reverse(maxPitch);
	manager.Reverse(overridePitch);
	manager.Reverse(pitch);
	manager.Reverse(blendEnabled);
	manager.Reverse(blendDuration);
	manager.Reverse(easingValue);
	if (manager.IsFailed()) {
		return false;
	}
	easing = easingValue <= kLastEaseType ? static_cast<EaseType>(easingValue) : EaseType::Linear;
	return true;
}

void CameraProfile::Validate() {
	const CameraProfile defaults{};
	distance = ConfigFile::Sanitize(distance, 0.1f, 500.0f, defaults.distance);
	fovY = ConfigFile::Sanitize(fovY, 0.1f, 2.5f, defaults.fovY);
	focusOffset.x = ConfigFile::Sanitize(focusOffset.x, -100.0f, 100.0f, 0.0f);
	focusOffset.y = ConfigFile::Sanitize(focusOffset.y, -100.0f, 100.0f, 0.0f);
	focusOffset.z = ConfigFile::Sanitize(focusOffset.z, -100.0f, 100.0f, 0.0f);
	followSharpness = ConfigFile::Sanitize(followSharpness, 0.1f, 100.0f, defaults.followSharpness);
	minPitch = ConfigFile::Sanitize(minPitch, -1.55f, 0.0f, defaults.minPitch);
	maxPitch = ConfigFile::Sanitize(maxPitch, 0.0f, 1.55f, defaults.maxPitch);
	pitch = ConfigFile::Sanitize(pitch, minPitch, maxPitch, std::clamp(defaults.pitch, minPitch, maxPitch));
	blendDuration = ConfigFile::Sanitize(blendDuration, 0.0f, 10.0f, defaults.blendDuration);
	if (static_cast<uint32_t>(easing) > kLastEaseType) {
		easing = EaseType::Linear;
	}
}

void CameraProfile::DrawImGui() {
#ifdef USE_IMGUI
	ImGui::SeparatorText("View");
	ImGui::DragFloat("Distance", &distance, 0.05f, 0.1f, 500.0f);
	ImGui::DragFloat("FovY", &fovY, 0.01f, 0.1f, 2.5f);
	ImGui::DragFloat3("Focus Offset", &focusOffset.x, 0.01f, -100.0f, 100.0f);
	ImGui::SetItemTooltip("x = camera right, y = world up, z = camera forward (horizontal)");
	ImGui::DragFloat("Follow Sharpness", &followSharpness, 0.1f, 0.1f, 100.0f);
	ImGui::DragFloat("Min Pitch", &minPitch, 0.01f, -1.55f, 0.0f);
	ImGui::DragFloat("Max Pitch", &maxPitch, 0.01f, 0.0f, 1.55f);
	ImGui::Checkbox("Override Pitch", &overridePitch);
	ImGui::BeginDisabled(!overridePitch);
	ImGui::DragFloat("Pitch", &pitch, 0.01f, minPitch, maxPitch);
	ImGui::EndDisabled();

	ImGui::SeparatorText("Blend (when entering this profile)");
	ImGui::Checkbox("Blend Enabled", &blendEnabled);
	ImGui::BeginDisabled(!blendEnabled);
	ImGui::DragFloat("Duration (sec)", &blendDuration, 0.01f, 0.0f, 10.0f);
	if (ImGui::BeginCombo("Easing", GetEaseLabel(easing))) {
		for (const EaseChoice& choice : kEaseChoices) {
			const bool selected = choice.type == easing;
			if (ImGui::Selectable(choice.label, selected)) {
				easing = choice.type;
			}
			if (selected) {
				ImGui::SetItemDefaultFocus();
			}
		}
		ImGui::EndCombo();
	}
	ImGui::EndDisabled();
#endif
}

// ================================================================
// CameraProfileSet
// ================================================================

CameraProfileSet::CameraProfileSet() {
	Reset(CameraProfile{});
}

bool CameraProfileSet::Load() {
	BinaryManager file;
	if (!file.Boot(kFileName)) {
		return false;
	}
	if (!ConfigFile::ReadVersion(file, kVersion)) {
		return false;
	}

	uint32_t count = 0;
	file.Reverse(count);
	if (file.IsFailed() || count == 0 || count > kMaxCount) {
		return false;
	}

	std::vector<CameraProfile> loaded(count);
	for (CameraProfile& profile : loaded) {
		if (!profile.Load(file)) {
			return false;
		}
	}

	profiles_ = std::move(loaded);
	Validate();
	return true;
}

bool CameraProfileSet::Save() const {
	BinaryManager file;
	file.Register(kVersion);
	file.Register(static_cast<uint32_t>(profiles_.size()));
	for (const CameraProfile& profile : profiles_) {
		profile.Save(file);
	}
	try {
		file.Write(kFileName);
	} catch (const std::exception&) {
		return false;
	}
	return true;
}

void CameraProfileSet::Reset(const CameraProfile& defaultProfile) {
	profiles_.clear();
	profiles_.push_back(defaultProfile);
	profiles_.front().name = kDefaultName;
	profiles_.front().Validate();
}

int CameraProfileSet::Find(const std::string& name) const {
	for (int i = 0; i < Count(); ++i) {
		if (profiles_[i].name == name) {
			return i;
		}
	}
	return -1;
}

int CameraProfileSet::Add(CameraProfile profile) {
	if (profiles_.size() >= kMaxCount) {
		return -1;
	}
	profile.name = MakeUniqueName(profile.name.empty() ? "Profile" : profile.name);
	profile.Validate();
	profiles_.push_back(std::move(profile));
	return Count() - 1;
}

bool CameraProfileSet::Remove(int index) {
	if (index <= 0 || index >= Count()) {
		return false;
	}
	profiles_.erase(profiles_.begin() + index);
	return true;
}

void CameraProfileSet::Rename(int index, const std::string& name) {
	if (index <= 0 || index >= Count()) {
		return;
	}
	profiles_[index].name = MakeUniqueName(name.empty() ? "Profile" : name, index);
}

void CameraProfileSet::Validate() {
	if (profiles_.empty()) {
		Reset(CameraProfile{});
		return;
	}
	if (profiles_.size() > kMaxCount) {
		profiles_.resize(kMaxCount);
	}

	profiles_.front().name = kDefaultName;
	for (int i = 0; i < Count(); ++i) {
		CameraProfile& profile = profiles_[i];
		profile.Validate();
		if (i > 0) {
			// 空・重複(Default含む)の名前は番号付きへ直す。前から順に確定させる
			const std::string base = profile.name.empty() ? "Profile" : profile.name;
			bool duplicated = profile.name.empty();
			for (int j = 0; j < i && !duplicated; ++j) {
				duplicated = profiles_[j].name == profile.name;
			}
			if (duplicated) {
				profile.name = MakeUniqueName(base, i);
			}
		}
	}
}

std::string CameraProfileSet::MakeUniqueName(const std::string& base, int ignoreIndex) const {
	auto isUsed = [&](const std::string& name) {
		for (int i = 0; i < Count(); ++i) {
			if (i != ignoreIndex && profiles_[i].name == name) {
				return true;
			}
		}
		return false;
	};

	if (!isUsed(base)) {
		return base;
	}
	for (int n = 2;; ++n) {
		std::string candidate = base + " (" + std::to_string(n) + ")";
		if (!isUsed(candidate)) {
			return candidate;
		}
	}
}
