#pragma once
#include "SoundTypes.h"
#include <Tool/Logger/Logger.h>

#include <array>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>
#include <wrl.h>

struct IXAudio2;
struct IXAudio2MasteringVoice;
struct IXAudio2SubmixVoice;
struct IXAudio2SourceVoice;

namespace SHEngine {

	class AudioClip;

	/**
	 * @class AudioEngine
	 * @brief XAudio2と全Voiceを所有するエンジン内部クラス
	 *
	 * Engineが所有し、Sound::SetAudioEngineで注入される。ゲーム側はSoundクラスを使う。
	 * Voiceはハンドル(VoiceHandle)で参照し、再生が終わったVoiceはUpdateで自動回収する。
	 * 回収済み・停止済みのハンドルに対する操作は何もしない。
	 */
	class AudioEngine {
	public:

		AudioEngine();
		~AudioEngine();

		AudioEngine(const AudioEngine&) = delete;
		AudioEngine& operator=(const AudioEngine&) = delete;

		// @brief 再生が終わったVoiceを回収する。毎フレーム呼ぶ
		void Update();

		// @brief 音声を取得する。未読み込みなら読み込んでキャッシュする
		// @param filePath "Assets/"から始まらない場合は"Assets/Audio/"を先頭に付ける
		// @return 読み込み失敗時はnullptr
		std::shared_ptr<AudioClip> GetClip(const std::string& filePath);

		// @brief どこからも参照されていない音声をキャッシュから破棄する
		void UnloadUnusedClips();

	public: // Voice操作

		// @brief Voiceを作成して再生を開始する
		VoiceHandle Play(const std::shared_ptr<AudioClip>& clip, SoundCategory category, const SoundPlayParam& param);

		// @brief 停止してVoiceを破棄する。ハンドルは無効になる
		void Stop(VoiceHandle handle);
		// @brief 一時停止する。Resumeで続きから再生
		void Pause(VoiceHandle handle);
		void Resume(VoiceHandle handle);

		// @brief 再生中か(一時停止中はfalse)
		bool IsPlaying(VoiceHandle handle) const;
		bool IsPaused(VoiceHandle handle) const;
		// @brief ハンドルが指すVoiceがまだ存在するか(再生中 or 一時停止中)
		bool IsAlive(VoiceHandle handle) const;

		void SetVolume(VoiceHandle handle, float volume);
		void SetPitch(VoiceHandle handle, float pitch);

		// @brief すべて(category指定時はそのカテゴリだけ)停止してVoiceを破棄する
		void StopAll();
		void StopAll(SoundCategory category);

	public: // 音量

		void SetMasterVolume(float volume);
		float GetMasterVolume() const { return masterVolume_; }

		void SetCategoryVolume(SoundCategory category, float volume);
		float GetCategoryVolume(SoundCategory category) const;

	private:

		enum class VoiceState : uint8_t {
			Free,
			Playing,
			Paused,
		};

		struct Voice {
			IXAudio2SourceVoice* source = nullptr;
			std::shared_ptr<AudioClip> clip;
			SoundCategory category = SoundCategory::SE;
			VoiceState state = VoiceState::Free;
			uint32_t generation = 0;
		};

		Voice* Find(VoiceHandle handle);
		const Voice* Find(VoiceHandle handle) const;

		// @brief SourceVoiceを破棄してスロットを空きに戻す
		void Release(uint32_t index);

		std::string NormalizePath(const std::string& filePath) const;

		Microsoft::WRL::ComPtr<IXAudio2> xAudio2_;
		IXAudio2MasteringVoice* masterVoice_ = nullptr;
		std::array<IXAudio2SubmixVoice*, kSoundCategoryCount> categoryVoices_{};

		float masterVolume_ = 1.0f;
		std::array<float, kSoundCategoryCount> categoryVolumes_{};

		std::vector<Voice> voices_;
		std::vector<uint32_t> freeIndices_;

		std::unordered_map<std::string, std::shared_ptr<AudioClip>> clips_;

		bool isMFStarted_ = false;

		Logger logger_ = GetLogger("Engine");
	};

} // namespace SHEngine
