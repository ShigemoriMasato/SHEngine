#include "Gimmick.h"
#include <Tool/Binary/BinaryManager.h>

void Gimmick::Initialize(const GimmickInitContext& context) {
	everInteracted_ = false;
	OnInitialize(context);
}

bool Gimmick::Update(const GimmickUpdateContext& context) {
	const bool interacted = area_.IsInteracted();
	if (interacted) {
		everInteracted_ = true;
		if (area_.GetState() == InteractAreaSystem::State::Active) {
			OnInteract(context);
		} else {
			OnReset(context);
		}
	}
	OnUpdate(context);
	return interacted;
}

void Gimmick::SaveState(BinaryManager& file) const {
	file.Register(everInteracted_);
	OnSaveState(file);
}

bool Gimmick::LoadState(BinaryManager& file) {
	bool everInteracted = false;
	if (!file.Reverse(everInteracted) || !OnLoadState(file)) {
		return false;
	}
	everInteracted_ = everInteracted;
	return true;
}
