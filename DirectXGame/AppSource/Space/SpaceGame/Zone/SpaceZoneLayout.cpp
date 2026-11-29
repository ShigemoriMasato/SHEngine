#include "SpaceZoneLayout.h"
#include <Space/SpaceGame/Common/ConfigFile.h>
#include <Tool/Binary/BinaryManager.h>
#include <exception>
#include <imgui/imgui.h>

// ================================================================
// SpaceZoneLayout
// ================================================================

void SpaceZoneLayout::Save(BinaryManager& manager) const {
	manager.Register(position);
	manager.Register(radius);
	manager.Register(height);
	manager.Register(cooldown);
}

bool SpaceZoneLayout::Load(BinaryManager& manager) {
	manager.Reverse(position);
	manager.Reverse(radius);
	manager.Reverse(height);
	manager.Reverse(cooldown);
	return !manager.IsFailed();
}

void SpaceZoneLayout::Validate(const SpaceZoneLayout& fallback) {
	position.x = ConfigFile::Sanitize(position.x, -1.0e6f, 1.0e6f, fallback.position.x);
	position.y = ConfigFile::Sanitize(position.y, -1.0e6f, 1.0e6f, fallback.position.y);
	position.z = ConfigFile::Sanitize(position.z, -1.0e6f, 1.0e6f, fallback.position.z);
	radius = ConfigFile::Sanitize(radius, 0.1f, 1000.0f, fallback.radius);
	height = ConfigFile::Sanitize(height, 0.1f, 1000.0f, fallback.height);
	cooldown = ConfigFile::Sanitize(cooldown, 0.0f, 3600.0f, fallback.cooldown);
}

bool SpaceZoneLayout::DrawImGui() {
	bool changed = false;
#ifdef USE_IMGUI
	changed |= ImGui::DragFloat3("Position", &position.x, 0.1f);
	changed |= ImGui::DragFloat("Radius", &radius, 0.05f, 0.1f, 1000.0f);
	changed |= ImGui::DragFloat("Height", &height, 0.05f, 0.1f, 1000.0f);
	changed |= ImGui::DragFloat("Cooldown (sec)", &cooldown, 0.05f, 0.0f, 3600.0f);
#endif
	return changed;
}

bool SpaceZoneLayout::Contains(const Vector3& point) const {
	if (point.y < position.y || point.y > position.y + height) {
		return false;
	}
	const float dx = point.x - position.x;
	const float dz = point.z - position.z;
	return dx * dx + dz * dz <= radius * radius;
}

Vector3 SpaceZoneLayout::GetCenter() const {
	return { position.x, position.y + height * 0.5f, position.z };
}

// ================================================================
// SpaceZoneLayoutFile
// ================================================================

bool SpaceZoneLayoutFile::Load(std::vector<Entry>& out) {
	BinaryManager file;
	if (!file.Boot(kFileName)) {
		return false;
	}
	if (!ConfigFile::ReadVersion(file, kVersion)) {
		return false;
	}

	uint32_t count = 0;
	file.Reverse(count);
	if (file.IsFailed() || count > kMaxCount) {
		return false;
	}

	std::vector<Entry> loaded(count);
	for (Entry& entry : loaded) {
		file.Reverse(entry.name);
		if (!entry.layout.Load(file)) {
			return false;
		}
		entry.layout.Validate(SpaceZoneLayout{});
	}

	out = std::move(loaded);
	return true;
}

bool SpaceZoneLayoutFile::Save(const std::vector<Entry>& entries) {
	BinaryManager file;
	file.Register(kVersion);
	file.Register(static_cast<uint32_t>(entries.size()));
	for (const Entry& entry : entries) {
		file.Register(entry.name);
		entry.layout.Save(file);
	}
	try {
		file.Write(kFileName);
	} catch (const std::exception&) {
		return false;
	}
	return true;
}
