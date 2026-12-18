#pragma once
#include "SoundTypes.h"
#include "VoiceState.h"

#include <memory>

struct IXAudio2SourceVoice;

namespace SHEngine {

	class AudioClip;

	/**
	 * @class AudioVoice
	 * @brief 1つの再生を表す。AudioEngineが所有し、スロットとして使い回す
	 *
	 * 操作への反応と次の状態は、現在の状態(IVoiceState)が決める。
	 * @note 破棄する前にStopでSourceVoiceを解放しておくこと
	 */
	class AudioVoice {
	public:

		AudioVoice();

		// @brief 再生を開始する。音量などを設定済みのSourceVoiceを渡す。空きスロットに対してだけ呼ぶ
		void Play(IXAudio2SourceVoice* source, const std::shared_ptr<AudioClip>& clip, SoundCategory category);

		// @return 再生が終わって空きになったらtrue
		bool Update();
		// @return 空きになったらtrue(もともと空きならfalse)
		bool Stop();
		void Pause();
		void Resume();

		bool IsFree() const { return state_->IsFree(); }
		bool IsPlaying() const { return state_->IsPlaying(); }
		bool IsPaused() const { return state_->IsPaused(); }

		void SetVolume(float volume);
		void SetPitch(float pitch);

		SoundCategory GetCategory() const { return category_; }
		// @brief 世代番号。空きになるたびに増え、古いハンドルを無効にする
		uint32_t GetGeneration() const { return generation_; }

	public: // 状態クラス用

		void StartSource();
		void StopSource();
		// @brief SourceVoiceを破棄し、世代を進める
		void ReleaseSource();
		// @brief 最後まで再生したか
		bool IsSourceFinished() const;

	private:

		// @brief 次の状態へ移る。nullptrなら何もしない
		// @return 空きになったらtrue
		bool ChangeState(std::unique_ptr<IVoiceState> next);

		std::unique_ptr<IVoiceState> state_;

		IXAudio2SourceVoice* source_ = nullptr;
		std::shared_ptr<AudioClip> clip_;
		SoundCategory category_ = SoundCategory::SE;
		uint32_t generation_ = 0;
	};

} // namespace SHEngine
