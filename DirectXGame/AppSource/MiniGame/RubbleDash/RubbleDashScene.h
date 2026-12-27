#pragma once
#include "Game.h"
#include "GameCamera.h"
#include "GameSound.h"
#include "Hud.h"
#include "RubbleParticles.h"
#include <Common/Player/PlayerModel.h>
#include <Render/PostEffect/BloomEffect.h>
#include <Scene/IScene.h>
#include <Tool/GpuProfiler/GpuProfiler.h>
#include <Tool/ImGui/ImGuiWindowManager.h>
#include <memory>

namespace RubbleDash {

	/// @brief ミニゲーム「突っ切る」のシーン。入力を読んで Game を進め、結果をカメラ・粒・音・画面表示へ渡す
	class RubbleDashScene : public IScene {
	public:

		void Initialize() override;
		std::unique_ptr<IScene> Update() override;
		void Draw() override;

	private:

		void Restart();
		/// @brief 本編へ戻る
		void BackToSpace();
		Input ReadInput(float deltaTime);
		/// @brief Game を進める。途中でカクついても遊びの速さが変わらないよう、細かく分ける
		/// @return 起きたことの合計
		Events StepGame(float deltaTime, Input input);
		/// @brief ぶつかった・撃ち抜いた瞬間に、時間をほぼ止める
		void HitStop(float seconds);
		void PlayHitStop(const Events& events);

		bool IsKeyTriggered(int dik) const;
		/// @brief 押した瞬間だけ true。wasPressed に前のフレームの状態を持っておく
		bool IsButtonTriggered(XBoxController button, bool& wasPressed) const;

		ImGuiWindowManager imguiManager_;
		GpuProfiler gpuProfiler_;
		PostEffectContext postEffectContext_;
		BloomEffect bloomEffect_;

		// particles_ が非所有で参照するため、それより前に宣言する(後に破棄される)
		std::unique_ptr<SHEngine::BufferContainer> container_;

		Game game_;
		GameCamera camera_;
		GameSound sound_;
		Hud hud_;
		PlayerModel playerModel_;
		std::unique_ptr<RubbleParticles> particles_;

		uint32_t round_ = 0;			// 何回目か。壁と瓦礫の並びを変えるのにも使う
		float speedScale_ = 1.0f;		// J / K で変える、流れる速さの倍率。やり直しても残る
		float shotBuffer_ = 0.0f;		// 撃つボタンを押してから、受け付けておく残り時間
		float hitStop_ = 0.0f;
		bool wasShootPressed_ = false;
		bool wasSkipPressed_ = false;
		bool wasRestartPressed_ = false;
		bool wasBackPressed_ = false;
	};
}
