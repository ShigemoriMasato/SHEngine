#include "MoveLimitVolume.h"
#include <Space/SpaceGame/Common/ConfigFile.h>
#include <Tool/Binary/BinaryManager.h>
#include <exception>

// ================================================================
// MoveLimitVolume
// ================================================================

MoveLimitVolume::MoveLimitVolume(const MoveLimitVolume& other)
	: group(other.group)
	, mode(other.mode)
	, shape(other.shape ? other.shape->Clone() : nullptr) {
}

MoveLimitVolume& MoveLimitVolume::operator=(const MoveLimitVolume& other) {
	if (this != &other) {
		group = other.group;
		mode = other.mode;
		shape = other.shape ? other.shape->Clone() : nullptr;
	}
	return *this;
}

void MoveLimitVolume::Save(BinaryManager& manager) const {
	manager.Register(group);
	manager.Register(static_cast<uint32_t>(mode));
	manager.Register(std::string(shape->GetTypeName()));
	shape->Save(manager);
}

bool MoveLimitVolume::Load(BinaryManager& manager) {
	uint32_t modeValue = 0;
	std::string typeName;
	manager.Reverse(group);
	manager.Reverse(modeValue);
	manager.Reverse(typeName);
	if (manager.IsFailed()) {
		return false;
	}
	mode = modeValue == static_cast<uint32_t>(Mode::KeepInside) ? Mode::KeepInside : Mode::KeepOutside;

	shape = MoveLimitShapeFactory::Create(typeName);
	if (!shape || !shape->Load(manager)) {
		return false;
	}
	shape->Validate();
	return true;
}

const char* MoveLimitVolume::ToString(Mode value) {
	switch (value) {
	case Mode::KeepInside:
		return "KeepInside";
	case Mode::KeepOutside:
		return "KeepOutside";
	}
	return "?";
}

// ================================================================
// MoveLimitFile
// ================================================================

bool MoveLimitFile::Load(std::vector<MoveLimitVolume>& out) {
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

	std::vector<MoveLimitVolume> loaded(count);
	for (MoveLimitVolume& volume : loaded) {
		if (!volume.Load(file)) {
			return false;
		}
	}

	out = std::move(loaded);
	return true;
}

bool MoveLimitFile::Save(const std::vector<MoveLimitVolume>& volumes) {
	BinaryManager file;
	file.Register(kVersion);
	file.Register(static_cast<uint32_t>(volumes.size()));
	for (const MoveLimitVolume& volume : volumes) {
		volume.Save(file);
	}
	try {
		file.Write(kFileName);
	} catch (const std::exception&) {
		return false;
	}
	return true;
}
