#include "SoundCuePlayer.h"
#include "Data/SoundCueAssetIO.h"
#include "SoundCueEditorLog.h"
#include <algorithm>

bool SoundCuePlayer::Load(const std::string& categoryName, const std::string& itemName) {
	SoundCueAsset asset;
	if (!SoundCueAssetIO::Load(asset, categoryName, itemName)) {
		return false;
	}
	SetAsset(asset);
	return true;
}

void SoundCuePlayer::SetAsset(const SoundCueAsset& asset) {
	asset_ = asset;
	asset_.Sort();

	const std::vector<std::string> paths = asset_.GetSoundPaths();
	// 使わなくなった音を放す (PlayOneShot で鳴っている音は止まらない)
	std::erase_if(sounds_, [&](const auto& pair) {
		return std::find(paths.begin(), paths.end(), pair.first) == paths.end();
	});
	for (const std::string& path : paths) {
		sounds_.try_emplace(path, path);
	}
}

void SoundCuePlayer::Update(float time) {
	const auto& cues = asset_.GetCues();
	for (const auto& cue : cues) {
		if (cue.time > time_) {
			if (cue.time <= time) {
				Fire(cue);
			} else {
				break;
			}
		}
	}
	time_ = time;
}

void SoundCuePlayer::Fire(const SoundCue& cue) const {
	const auto it = sounds_.find(cue.soundPath);
	if (it == sounds_.end()) {
		SoundCueEditorLog::Get()->warn("SoundCuePlayer: no sound is set for the cue at {:.2f}s", cue.time);
		return;
	}
	// 同じ音が続けて来ても重ねて鳴らす
	it->second.PlayOneShot({ .volume = cue.volume, .pitch = cue.pitch });
}
