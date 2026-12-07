#include "AreaTriggerVolume.h"
#include <Space/SpaceGame/Common/ConfigFile.h>
#include <Tool/Binary/BinaryManager.h>
#include <algorithm>
#include <exception>

// ================================================================
// AreaTriggerVolume
// ================================================================

AreaTriggerVolume::AreaTriggerVolume(const AreaTriggerVolume& other)
	: trigger(other.trigger)
	, fadeDistance(other.fadeDistance)
	, shape(other.shape ? other.shape->Clone() : nullptr) {
}

AreaTriggerVolume& AreaTriggerVolume::operator=(const AreaTriggerVolume& other) {
	if (this != &other) {
		trigger = other.trigger;
		fadeDistance = other.fadeDistance;
		shape = other.shape ? other.shape->Clone() : nullptr;
	}
	return *this;
}

float AreaTriggerVolume::GetInfluence(const Vector3& point) const {
	const float distance = shape->Distance(point);
	if (distance <= 0.0f) {
		return 1.0f;
	}
	if (fadeDistance <= 0.0f) {
		return 0.0f;
	}
	return std::max(1.0f - distance / fadeDistance, 0.0f);
}

void AreaTriggerVolume::Save(BinaryManager& manager) const {
	manager.Register(trigger);
	manager.Register(fadeDistance);
	manager.Register(std::string(shape->GetTypeName()));
	shape->Save(manager);
}

bool AreaTriggerVolume::Load(BinaryManager& manager) {
	std::string typeName;
	manager.Reverse(trigger);
	manager.Reverse(fadeDistance);
	manager.Reverse(typeName);
	if (manager.IsFailed()) {
		return false;
	}

	shape = AreaShapeFactory::Create(typeName);
	if (!shape || !shape->Load(manager)) {
		return false;
	}
	Validate();
	return true;
}

void AreaTriggerVolume::Validate() {
	fadeDistance = ConfigFile::Sanitize(fadeDistance, 0.0f, kMaxFadeDistance, 0.0f);
	shape->Validate();
}

// ================================================================
// AreaTriggerFile
// ================================================================

bool AreaTriggerFile::Load(std::vector<AreaTriggerVolume>& out) {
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

	std::vector<AreaTriggerVolume> loaded(count);
	for (AreaTriggerVolume& volume : loaded) {
		if (!volume.Load(file)) {
			return false;
		}
	}

	out = std::move(loaded);
	return true;
}

bool AreaTriggerFile::Save(const std::vector<AreaTriggerVolume>& volumes) {
	BinaryManager file;
	file.Register(kVersion);
	file.Register(static_cast<uint32_t>(volumes.size()));
	for (const AreaTriggerVolume& volume : volumes) {
		volume.Save(file);
	}
	try {
		file.Write(kFileName);
	} catch (const std::exception&) {
		return false;
	}
	return true;
}
