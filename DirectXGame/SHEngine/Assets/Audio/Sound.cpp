#include "Sound.h"
#include "AudioEngine.h"
#include "Data/AudioClip.h"

#include <cmath>
#include <utility>

using namespace SHEngine;

Sound::Sound(const std::string& filePath, SoundCategory category) {
	Load(filePath, category);
}

Sound::~Sound() {
	Stop();
}

Sound::Sound(Sound&& other) noexcept
	: filePath_(std::move(other.filePath_)),
	clip_(std::move(other.clip_)),
	category_(other.category_),
	handle_(std::exchange(other.handle_, VoiceHandle{})),
	lastParam_(other.lastParam_),
	volume_(other.volume_),
	pitch_(other.pitch_) {
}

Sound& Sound::operator=(Sound&& other) noexcept {
	if (this != &other) {
		Stop();
		filePath_ = std::move(other.filePath_);
		clip_ = std::move(other.clip_);
		category_ = other.category_;
		handle_ = std::exchange(other.handle_, VoiceHandle{});
		lastParam_ = other.lastParam_;
		volume_ = other.volume_;
		pitch_ = other.pitch_;
	}
	return *this;
}

void Sound::Load(const std::string& filePath, SoundCategory category) {
	Stop();
	filePath_ = filePath;
	category_ = category;
	clip_.reset();
	EnsureLoaded();
}

bool Sound::EnsureLoaded() const {
	if (!clip_ && audioEngine_ && !filePath_.empty()) {
		clip_ = audioEngine_->GetClip(filePath_);
	}
	return clip_ != nullptr;
}

void Sound::Play(const SoundPlayParam& param) {
	if (!audioEngine_ || !EnsureLoaded()) {
		return;
	}
	audioEngine_->Stop(handle_);

	lastParam_ = param;
	SoundPlayParam applied = param;
	applied.volume = volume_ * param.volume;
	applied.pitch = pitch_ * param.pitch;
	handle_ = audioEngine_->Play(clip_, category_, applied);
}

void Sound::PlayOneShot(const SoundPlayParam& param) const {
	if (!audioEngine_ || !EnsureLoaded()) {
		return;
	}
	SoundPlayParam applied = param;
	applied.volume = volume_ * param.volume;
	applied.pitch = pitch_ * param.pitch;
	audioEngine_->Play(clip_, category_, applied);
}

void Sound::Stop() {
	if (audioEngine_) {
		audioEngine_->Stop(handle_);
	}
	handle_ = {};
}

void Sound::Pause() {
	if (audioEngine_) {
		audioEngine_->Pause(handle_);
	}
}

void Sound::Resume() {
	if (audioEngine_) {
		audioEngine_->Resume(handle_);
	}
}

bool Sound::IsPlaying() const {
	return audioEngine_ && audioEngine_->IsPlaying(handle_);
}

bool Sound::IsPaused() const {
	return audioEngine_ && audioEngine_->IsPaused(handle_);
}

void Sound::SetVolume(float volume) {
	volume_ = volume;
	if (audioEngine_) {
		audioEngine_->SetVolume(handle_, volume_ * lastParam_.volume);
	}
}

void Sound::SetPitch(float pitch) {
	pitch_ = pitch;
	if (audioEngine_) {
		audioEngine_->SetPitch(handle_, pitch_ * lastParam_.pitch);
	}
}

void Sound::QuickPlay(const std::string& filePath, const SoundPlayParam& param, SoundCategory category) {
	if (!audioEngine_) {
		return;
	}
	audioEngine_->Play(audioEngine_->GetClip(filePath), category, param);
}

void Sound::SetMasterVolume(float volume) {
	if (audioEngine_) {
		audioEngine_->SetMasterVolume(volume);
	}
}

float Sound::GetMasterVolume() {
	return audioEngine_ ? audioEngine_->GetMasterVolume() : 0.0f;
}

void Sound::SetCategoryVolume(SoundCategory category, float volume) {
	if (audioEngine_) {
		audioEngine_->SetCategoryVolume(category, volume);
	}
}

float Sound::GetCategoryVolume(SoundCategory category) {
	return audioEngine_ ? audioEngine_->GetCategoryVolume(category) : 0.0f;
}

void Sound::StopAll() {
	if (audioEngine_) {
		audioEngine_->StopAll();
	}
}

void Sound::StopAll(SoundCategory category) {
	if (audioEngine_) {
		audioEngine_->StopAll(category);
	}
}

float Sound::Semitones(float semitones) {
	return std::pow(2.0f, semitones / 12.0f);
}
