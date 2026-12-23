#include "SoundCueAsset.h"
#include <algorithm>

bool SoundCue::operator==(const SoundCue& other) const {
	return time == other.time && soundPath == other.soundPath &&
		volume == other.volume && pitch == other.pitch;
}

uint32_t SoundCueAsset::AddCue(const SoundCue& cue) {
	SoundCue& added = cues_.emplace_back(cue);
	added.id = nextId_++;
	return added.id;
}

bool SoundCueAsset::RemoveCue(uint32_t id) {
	const auto it = std::find_if(cues_.begin(), cues_.end(), [id](const SoundCue& cue) { return cue.id == id; });
	if (it == cues_.end()) {
		return false;
	}
	cues_.erase(it);
	return true;
}

SoundCue* SoundCueAsset::FindCue(uint32_t id) {
	for (SoundCue& cue : cues_) {
		if (cue.id == id) return &cue;
	}
	return nullptr;
}

const SoundCue* SoundCueAsset::FindCue(uint32_t id) const {
	for (const SoundCue& cue : cues_) {
		if (cue.id == id) return &cue;
	}
	return nullptr;
}

void SoundCueAsset::Sort() {
	// 同じ時刻のキューは、置いた順を保つ
	std::stable_sort(cues_.begin(), cues_.end(), [](const SoundCue& a, const SoundCue& b) { return a.time < b.time; });
	if (!cues_.empty()) {
		duration = std::max(duration, cues_.back().time);
	}
}

std::vector<std::string> SoundCueAsset::GetSoundPaths() const {
	std::vector<std::string> paths;
	for (const SoundCue& cue : cues_) {
		if (!cue.soundPath.empty() && std::find(paths.begin(), paths.end(), cue.soundPath) == paths.end()) {
			paths.push_back(cue.soundPath);
		}
	}
	return paths;
}

bool SoundCueAsset::operator==(const SoundCueAsset& other) const {
	return duration == other.duration && cues_ == other.cues_;
}
