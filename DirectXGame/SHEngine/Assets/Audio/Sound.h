#pragma once
#include "SoundTypes.h"
#include <memory>
#include <string>

namespace SHEngine {

	class AudioEngine;
	class AudioClip;

	/**
	 * @class Sound
	 * @brief ゲーム側から使う音声クラス。パスを渡してPlayするだけで鳴る
	 *
	 * 1インスタンスにつき「操作できる再生」を1つ持つ(Play / Stop / Pause / Resume / SetVolume ...)。
	 * 同じ音を重ねて鳴らしたいときはPlayOneShotを使う(鳴らしっぱなしで、終わると自動で回収される)。
	 * インスタンスが破棄されるとPlayで鳴らした音は止まる。PlayOneShotの音は止まらない。
	 *
	 * @code
	 * Sound bgm("BGM/title.mp3", SoundCategory::BGM);
	 * bgm.Play({ .loop = true });
	 *
	 * Sound jump("SE/jump.wav");
	 * jump.PlayOneShot({ .pitch = Sound::Semitones(3.0f) });
	 *
	 * Sound::QuickPlay("SE/hit.wav"); // インスタンスを持たずに鳴らす
	 * @endcode
	 */
	class Sound {
	public:

		// @brief Engineが呼ぶ。nullptrを渡すと以降の操作はすべて無視される
		static void SetAudioEngine(AudioEngine* audioEngine) { audioEngine_ = audioEngine; }

		Sound() = default;
		// @param filePath "Assets/"から始まらない場合は"Assets/Audio/"からの相対パスとして扱う
		explicit Sound(const std::string& filePath, SoundCategory category = SoundCategory::SE);
		~Sound();

		Sound(const Sound&) = delete;
		Sound& operator=(const Sound&) = delete;
		Sound(Sound&& other) noexcept;
		Sound& operator=(Sound&& other) noexcept;

		// @brief 音声を読み込む(差し替える)。再生中の音は止まる
		void Load(const std::string& filePath, SoundCategory category = SoundCategory::SE);

	public: // 再生

		// @brief 頭から再生する。既に鳴っている場合は止めてから鳴らし直す
		void Play(const SoundPlayParam& param = {});

		// @brief 重ねて鳴らす。Stop等では止められない(StopAllでは止まる)
		void PlayOneShot(const SoundPlayParam& param = {}) const;

		// @brief 停止する。次のPlayは頭から
		void Stop();
		// @brief 一時停止する。Resumeで続きから再生
		void Pause();
		// @brief 一時停止した位置から再生を再開する
		void Resume();

		// @brief Playの音が再生中か(一時停止中はfalse)
		bool IsPlaying() const;
		bool IsPaused() const;

	public: // 設定

		// @brief 音量(1.0fで原音)。再生中の音にもすぐ反映され、PlayOneShotにも適用される
		// 最終的な音量 = 全体 x カテゴリ x Sound x SoundPlayParam::volume
		void SetVolume(float volume);
		float GetVolume() const { return volume_; }

		// @brief ピッチ倍率。再生中の音にもすぐ反映され、PlayOneShotにも適用される
		// 最終的なピッチ = Sound x SoundPlayParam::pitch (kSoundMinPitch ~ kSoundMaxPitchに丸められる)
		void SetPitch(float pitch);
		float GetPitch() const { return pitch_; }

		SoundCategory GetCategory() const { return category_; }
		bool IsLoaded() const { return EnsureLoaded(); }

	public: // static

		// @brief インスタンスを作らずに鳴らす(鳴らしっぱなし)
		static void QuickPlay(const std::string& filePath, const SoundPlayParam& param = {}, SoundCategory category = SoundCategory::SE);

		static void SetMasterVolume(float volume);
		static float GetMasterVolume();
		static void SetCategoryVolume(SoundCategory category, float volume);
		static float GetCategoryVolume(SoundCategory category);

		// @brief 鳴っている音をすべて止める(PlayOneShot / QuickPlay含む)
		static void StopAll();
		static void StopAll(SoundCategory category);

		// @brief 半音単位の値をピッチ倍率に変換する。+12で2.0f(1オクターブ上), -12で0.5f
		static float Semitones(float semitones);

	private:

		// @brief 未読み込みなら読み込む。Engine初期化前に作られたSoundは初回再生時に読み込まれる
		bool EnsureLoaded() const;

		static inline AudioEngine* audioEngine_ = nullptr;

		std::string filePath_;
		mutable std::shared_ptr<AudioClip> clip_;
		SoundCategory category_ = SoundCategory::SE;
		VoiceHandle handle_;
		SoundPlayParam lastParam_;	///< 最後にPlayした時の設定。SetVolume/SetPitchで掛け直すために保持

		float volume_ = 1.0f;
		float pitch_ = 1.0f;
	};

} // namespace SHEngine
