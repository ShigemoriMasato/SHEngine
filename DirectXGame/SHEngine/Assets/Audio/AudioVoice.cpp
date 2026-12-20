#include "AudioVoice.h"
#include "Data/AudioClip.h"

#include <xaudio2.h>

#include <algorithm>
#include <cassert>
#include <utility>

using namespace SHEngine;

AudioVoice::AudioVoice() : state_(std::make_unique<FreeState>()) {
}

void AudioVoice::Play(IXAudio2SourceVoice* source, const std::shared_ptr<AudioClip>& clip, SoundCategory category) {
	assert(IsFree() && "使用中のAudioVoiceに対してPlayが呼ばれました");
	source_ = source;
	clip_ = clip;
	category_ = category;
	ChangeState(state_->Play());
}

bool AudioVoice::Update() {
	return ChangeState(state_->Update(*this));
}

bool AudioVoice::Stop() {
	return ChangeState(state_->Stop());
}

void AudioVoice::Pause() {
	ChangeState(state_->Pause());
}

void AudioVoice::Resume() {
	ChangeState(state_->Resume());
}

void AudioVoice::SetVolume(float volume) {
	source_->SetVolume((std::max)(volume, 0.0f));
}

void AudioVoice::SetPitch(float pitch) {
	source_->SetFrequencyRatio(std::clamp(pitch, kSoundMinPitch, kSoundMaxPitch));
}

void AudioVoice::StartSource() {
	source_->Start();
}

void AudioVoice::StopSource() {
	source_->Stop();
}

void AudioVoice::ReleaseSource() {
	// DestroyVoiceはオーディオスレッドの処理完了を待つので、以降バッファ(clip)を解放してよい
	source_->DestroyVoice();
	source_ = nullptr;
	clip_.reset();
	generation_++;
}

bool AudioVoice::IsSourceFinished() const {
	XAUDIO2_VOICE_STATE state{};
	source_->GetState(&state, XAUDIO2_VOICE_NOSAMPLESPLAYED);
	return state.BuffersQueued == 0;
}

bool AudioVoice::ChangeState(std::unique_ptr<IVoiceState> next) {
	if (!next) {
		return false;
	}
	state_ = std::move(next);
	state_->Enter(*this);
	return state_->IsFree();
}
