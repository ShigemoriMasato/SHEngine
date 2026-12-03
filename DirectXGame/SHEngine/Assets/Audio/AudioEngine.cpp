#include "AudioEngine.h"
#include "Data/AudioClip.h"

#include <xaudio2.h>
#include <mfapi.h>

#include <algorithm>
#include <cassert>

#pragma comment(lib, "xaudio2.lib")
#pragma comment(lib, "Mf.lib")
#pragma comment(lib, "mfplat.lib")
#pragma comment(lib, "Mfreadwrite.lib")
#pragma comment(lib, "mfuuid.lib")

using namespace SHEngine;

static_assert(kSoundMinPitch == XAUDIO2_MIN_FREQ_RATIO);
static_assert(kSoundMaxPitch <= XAUDIO2_MAX_FREQ_RATIO);

AudioEngine::AudioEngine() {
	categoryVolumes_.fill(1.0f);

	// MediaFoundation(MP3デコード用)。COMの初期化はEngine側で済んでいる前提
	HRESULT hr = MFStartup(MF_VERSION, MFSTARTUP_NOSOCKET);
	isMFStarted_ = SUCCEEDED(hr);
	if (!isMFStarted_) {
		logger_->error("AudioEngine: MFStartup failed (hr = {:#x})", static_cast<uint32_t>(hr));
	}

	hr = XAudio2Create(&xAudio2_, 0, XAUDIO2_DEFAULT_PROCESSOR);
	if (FAILED(hr)) {
		logger_->error("AudioEngine: XAudio2Create failed (hr = {:#x})", static_cast<uint32_t>(hr));
		xAudio2_.Reset();
		return;
	}

	// オーディオデバイスが無い環境では失敗する。その場合は無音で動作を続ける
	hr = xAudio2_->CreateMasteringVoice(&masterVoice_);
	if (FAILED(hr)) {
		logger_->error("AudioEngine: CreateMasteringVoice failed (hr = {:#x}). Audio is disabled.", static_cast<uint32_t>(hr));
		masterVoice_ = nullptr;
		xAudio2_.Reset();
		return;
	}

	// カテゴリごとのSubmixVoice。SourceVoice → Submix(カテゴリ音量) → Master(全体音量)
	XAUDIO2_VOICE_DETAILS details{};
	masterVoice_->GetVoiceDetails(&details);
	for (auto& submix : categoryVoices_) {
		hr = xAudio2_->CreateSubmixVoice(&submix, details.InputChannels, details.InputSampleRate);
		if (FAILED(hr)) {
			logger_->error("AudioEngine: CreateSubmixVoice failed (hr = {:#x})", static_cast<uint32_t>(hr));
			submix = nullptr;
		}
	}
}

AudioEngine::~AudioEngine() {
	// 破棄順: SourceVoice → SubmixVoice → MasteringVoice → IXAudio2 → 音声データ
	for (uint32_t i = 0; i < voices_.size(); i++) {
		if (voices_[i].state != VoiceState::Free) {
			Release(i);
		}
	}
	for (auto& submix : categoryVoices_) {
		if (submix) {
			submix->DestroyVoice();
			submix = nullptr;
		}
	}
	if (masterVoice_) {
		masterVoice_->DestroyVoice();
		masterVoice_ = nullptr;
	}
	xAudio2_.Reset();
	clips_.clear();

	if (isMFStarted_) {
		MFShutdown();
	}
}

void AudioEngine::Update() {
	for (uint32_t i = 0; i < voices_.size(); i++) {
		Voice& voice = voices_[i];
		if (voice.state != VoiceState::Playing) {
			continue;
		}
		XAUDIO2_VOICE_STATE state{};
		voice.source->GetState(&state, XAUDIO2_VOICE_NOSAMPLESPLAYED);
		if (state.BuffersQueued == 0) {
			Release(i);
		}
	}
}

std::shared_ptr<AudioClip> AudioEngine::GetClip(const std::string& filePath) {
	std::string path = NormalizePath(filePath);

	auto it = clips_.find(path);
	if (it != clips_.end()) {
		return it->second;
	}

	std::shared_ptr<AudioClip> clip = AudioClip::Load(path);
	if (!clip) {
		logger_->error("AudioEngine: Failed to load audio \"{}\"", path);
		assert(false && "Failed to load audio");
		return nullptr;
	}

	clips_.emplace(path, clip);
	return clip;
}

void AudioEngine::UnloadUnusedClips() {
	std::erase_if(clips_, [](const auto& pair) { return pair.second.use_count() == 1; });
}

VoiceHandle AudioEngine::Play(const std::shared_ptr<AudioClip>& clip, SoundCategory category, const SoundPlayParam& param) {
	if (!xAudio2_ || !clip) {
		return {};
	}

	// カテゴリのSubmixへ送る。Submixの作成に失敗していればMasterへ直接送る
	IXAudio2SubmixVoice* submix = categoryVoices_[static_cast<size_t>(category)];
	XAUDIO2_SEND_DESCRIPTOR send{ 0, submix };
	XAUDIO2_VOICE_SENDS sends{ 1, &send };

	IXAudio2SourceVoice* source = nullptr;
	// MaxFrequencyRatioの既定値は2.0なので、kSoundMaxPitchまで上げられるよう指定する
	HRESULT hr = xAudio2_->CreateSourceVoice(&source, clip->GetFormat(), 0, kSoundMaxPitch, nullptr, submix ? &sends : nullptr);
	if (FAILED(hr)) {
		logger_->error("AudioEngine: CreateSourceVoice failed \"{}\" (hr = {:#x})", clip->GetPath(), static_cast<uint32_t>(hr));
		return {};
	}

	XAUDIO2_BUFFER buffer{};
	buffer.pAudioData = clip->GetData().data();
	buffer.AudioBytes = static_cast<UINT32>(clip->GetData().size());
	buffer.Flags = XAUDIO2_END_OF_STREAM;
	buffer.LoopCount = param.loop ? XAUDIO2_LOOP_INFINITE : 0;

	hr = source->SubmitSourceBuffer(&buffer);
	if (FAILED(hr)) {
		logger_->error("AudioEngine: SubmitSourceBuffer failed \"{}\" (hr = {:#x})", clip->GetPath(), static_cast<uint32_t>(hr));
		source->DestroyVoice();
		return {};
	}

	// 鳴り始めから狙った音程・音量になるよう、Startより前に設定する
	source->SetFrequencyRatio(std::clamp(param.pitch, kSoundMinPitch, kSoundMaxPitch));
	source->SetVolume((std::max)(param.volume, 0.0f));
	source->Start();

	uint32_t index;
	if (!freeIndices_.empty()) {
		index = freeIndices_.back();
		freeIndices_.pop_back();
	} else {
		index = static_cast<uint32_t>(voices_.size());
		voices_.emplace_back();
	}

	Voice& voice = voices_[index];
	voice.source = source;
	voice.clip = clip;
	voice.category = category;
	voice.state = VoiceState::Playing;

	return VoiceHandle{ index, voice.generation };
}

void AudioEngine::Stop(VoiceHandle handle) {
	if (Find(handle)) {
		Release(handle.index);
	}
}

void AudioEngine::Pause(VoiceHandle handle) {
	Voice* voice = Find(handle);
	if (voice && voice->state == VoiceState::Playing) {
		voice->source->Stop();
		voice->state = VoiceState::Paused;
	}
}

void AudioEngine::Resume(VoiceHandle handle) {
	Voice* voice = Find(handle);
	if (voice && voice->state == VoiceState::Paused) {
		voice->source->Start();
		voice->state = VoiceState::Playing;
	}
}

bool AudioEngine::IsPlaying(VoiceHandle handle) const {
	const Voice* voice = Find(handle);
	return voice && voice->state == VoiceState::Playing;
}

bool AudioEngine::IsPaused(VoiceHandle handle) const {
	const Voice* voice = Find(handle);
	return voice && voice->state == VoiceState::Paused;
}

bool AudioEngine::IsAlive(VoiceHandle handle) const {
	return Find(handle) != nullptr;
}

void AudioEngine::SetVolume(VoiceHandle handle, float volume) {
	if (Voice* voice = Find(handle)) {
		voice->source->SetVolume((std::max)(volume, 0.0f));
	}
}

void AudioEngine::SetPitch(VoiceHandle handle, float pitch) {
	if (Voice* voice = Find(handle)) {
		voice->source->SetFrequencyRatio(std::clamp(pitch, kSoundMinPitch, kSoundMaxPitch));
	}
}

void AudioEngine::StopAll() {
	for (uint32_t i = 0; i < voices_.size(); i++) {
		if (voices_[i].state != VoiceState::Free) {
			Release(i);
		}
	}
}

void AudioEngine::StopAll(SoundCategory category) {
	for (uint32_t i = 0; i < voices_.size(); i++) {
		if (voices_[i].state != VoiceState::Free && voices_[i].category == category) {
			Release(i);
		}
	}
}

void AudioEngine::SetMasterVolume(float volume) {
	masterVolume_ = (std::max)(volume, 0.0f);
	if (masterVoice_) {
		masterVoice_->SetVolume(masterVolume_);
	}
}

void AudioEngine::SetCategoryVolume(SoundCategory category, float volume) {
	size_t index = static_cast<size_t>(category);
	categoryVolumes_[index] = (std::max)(volume, 0.0f);
	if (categoryVoices_[index]) {
		categoryVoices_[index]->SetVolume(categoryVolumes_[index]);
	}
}

float AudioEngine::GetCategoryVolume(SoundCategory category) const {
	return categoryVolumes_[static_cast<size_t>(category)];
}

AudioEngine::Voice* AudioEngine::Find(VoiceHandle handle) {
	return const_cast<Voice*>(static_cast<const AudioEngine*>(this)->Find(handle));
}

const AudioEngine::Voice* AudioEngine::Find(VoiceHandle handle) const {
	if (handle.index >= voices_.size()) {
		return nullptr;
	}
	const Voice& voice = voices_[handle.index];
	if (voice.state == VoiceState::Free || voice.generation != handle.generation) {
		return nullptr;
	}
	return &voice;
}

void AudioEngine::Release(uint32_t index) {
	Voice& voice = voices_[index];
	// DestroyVoiceはオーディオスレッドの処理完了を待つので、以降バッファ(clip)を解放してよい
	voice.source->DestroyVoice();
	voice.source = nullptr;
	voice.clip.reset();
	voice.state = VoiceState::Free;
	voice.generation++;
	freeIndices_.push_back(index);
}

std::string AudioEngine::NormalizePath(const std::string& filePath) const {
	std::string path = filePath;
	std::replace(path.begin(), path.end(), '\\', '/');
	if (path.rfind("Assets/", 0) != 0) {
		path = "Assets/Audio/" + path;
	}
	return path;
}
