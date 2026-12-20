#pragma once
#include <memory>

namespace SHEngine {

	class AudioVoice;

	/**
	 * @class IVoiceState
	 * @brief AudioVoiceの状態の基底クラス(State Pattern)
	 *
	 * 操作を受けて次の状態へ移るなら、その状態を返す。nullptrなら今の状態を続ける。
	 * 既定ではどの操作も無視するので、派生クラスは反応する操作だけをオーバーライドする。
	 *
	 *   Free --Play--> Playing --Pause--> Paused
	 *                  Playing <-Resume-- Paused
	 *   Playing --再生終了/Stop--> Free
	 *   Paused  --Stop----------> Free
	 */
	class IVoiceState {
	public:

		virtual ~IVoiceState() = default;

		// @brief この状態に入ったときに1回だけ呼ばれる
		virtual void Enter(AudioVoice& voice) = 0;

		// @brief 毎フレーム呼ばれる
		virtual std::unique_ptr<IVoiceState> Update(const AudioVoice& voice);

		virtual std::unique_ptr<IVoiceState> Play();
		virtual std::unique_ptr<IVoiceState> Pause();
		virtual std::unique_ptr<IVoiceState> Resume();
		virtual std::unique_ptr<IVoiceState> Stop();

		virtual bool IsFree() const { return false; }
		virtual bool IsPlaying() const { return false; }
		virtual bool IsPaused() const { return false; }
	};

	// @brief 未使用。入ったときにSourceVoiceを破棄し、Playされるのを待つ
	class FreeState : public IVoiceState {
	public:
		void Enter(AudioVoice& voice) override;
		std::unique_ptr<IVoiceState> Play() override;
		bool IsFree() const override { return true; }
	};

	// @brief 再生中。最後まで再生したら自分でFreeへ移る
	class PlayingState : public IVoiceState {
	public:
		void Enter(AudioVoice& voice) override;
		std::unique_ptr<IVoiceState> Update(const AudioVoice& voice) override;
		std::unique_ptr<IVoiceState> Pause() override;
		std::unique_ptr<IVoiceState> Stop() override;
		bool IsPlaying() const override { return true; }
	};

	// @brief 一時停止中。Resumeで続きから再生する
	class PausedState : public IVoiceState {
	public:
		void Enter(AudioVoice& voice) override;
		std::unique_ptr<IVoiceState> Resume() override;
		std::unique_ptr<IVoiceState> Stop() override;
		bool IsPaused() const override { return true; }
	};

} // namespace SHEngine
