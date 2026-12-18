#include "VoiceState.h"
#include "AudioVoice.h"

using namespace SHEngine;

// ================- IVoiceState(既定では何もしない) -================

std::unique_ptr<IVoiceState> IVoiceState::Update(const AudioVoice&) { return nullptr; }
std::unique_ptr<IVoiceState> IVoiceState::Play() { return nullptr; }
std::unique_ptr<IVoiceState> IVoiceState::Pause() { return nullptr; }
std::unique_ptr<IVoiceState> IVoiceState::Resume() { return nullptr; }
std::unique_ptr<IVoiceState> IVoiceState::Stop() { return nullptr; }

// ================- FreeState -================

void FreeState::Enter(AudioVoice& voice) {
	voice.ReleaseSource();
}

std::unique_ptr<IVoiceState> FreeState::Play() {
	return std::make_unique<PlayingState>();
}

// ================- PlayingState -================

void PlayingState::Enter(AudioVoice& voice) {
	voice.StartSource();
}

std::unique_ptr<IVoiceState> PlayingState::Update(const AudioVoice& voice) {
	if (voice.IsSourceFinished()) {
		return std::make_unique<FreeState>();
	}
	return nullptr;
}

std::unique_ptr<IVoiceState> PlayingState::Pause() {
	return std::make_unique<PausedState>();
}

std::unique_ptr<IVoiceState> PlayingState::Stop() {
	return std::make_unique<FreeState>();
}

// ================- PausedState -================

void PausedState::Enter(AudioVoice& voice) {
	voice.StopSource();
}

std::unique_ptr<IVoiceState> PausedState::Resume() {
	return std::make_unique<PlayingState>();
}

std::unique_ptr<IVoiceState> PausedState::Stop() {
	return std::make_unique<FreeState>();
}
