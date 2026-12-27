#include "RubbleDashScene.h"
#include <Common/KeyConfig/KeyManager.h>
#include <Scene/Transition/FadeTransition.h>
#include <Space/SpaceScene.h>

namespace RubbleDash {

	namespace {
		constexpr float kMaxDeltaTime = 1.0f / 10.0f;	// ヒッチ時の大移動を防ぐ
		constexpr float kStepTime = 1.0f / 60.0f;
		constexpr float kShotBufferSeconds = 0.25f;
		constexpr float kHitStopScale = 0.05f;			// 止めている間の時間の進み方
		constexpr float kFullSpeed = 120.0f;			// この速さで、速さの演出が最大になる
	}

	void RubbleDashScene::Initialize() {
		const auto size = commonData_->display->GetTextureData()->GetSize();

		container_ = std::make_unique<SHEngine::BufferContainer>(32, "RubbleDash");
		postEffectContext_.Initialize(size.first, size.second);
		bloomEffect_.Initialize(engine_);
		bloomEffect_.SetMaskTexture(commonData_->display->GetTextureAllData()[1]->GetHandle());

		imguiManager_.Add([&]() {
			gpuProfiler_.DrawImGui();
			}, "GpuProfiler");
		imguiManager_.PushGroup("PostEffect");
		imguiManager_.Add([&]() {
			bloomEffect_.DrawImGui();
			}, "Bloom");
		imguiManager_.PopGroup();

		particles_ = std::make_unique<RubbleParticles>(container_.get(), computeContext_);
		playerModel_.Initialize(modelManager_);
		camera_.Initialize({ static_cast<float>(size.first), static_cast<float>(size.second) });
		sound_.Initialize();
		hud_.Initialize(engine_);

		round_ = 0;
		Restart();
	}

	void RubbleDashScene::Restart() {
		// チュートリアルは最初の1回だけ。本編のやり直しでは、すぐに飛び始める
		const bool withTutorial = round_ == 0 || game_.GetPhase() == Game::Phase::Tutorial;
		++round_;
		game_.Reset(round_, withTutorial);
		particles_->Reset();
		camera_.Snap(game_);
		hud_.Reset();
		shotBuffer_ = 0.0f;
		hitStop_ = 0.0f;
	}

	void RubbleDashScene::BackToSpace() {
		commonData_->transition.Start(std::make_unique<FadeTransition>(), [] { return std::make_unique<SpaceScene>(); });
	}

	std::unique_ptr<IScene> RubbleDashScene::Update() {
		commonData_->keyManager->Update();
		gpuProfiler_.Collect(computeContext_, directContext_);

		const float realDeltaTime = std::min(engine_->GetDeltaTime(), kMaxDeltaTime);
		const bool isRestartPressed = IsButtonTriggered(XBoxController::kStart, wasRestartPressed_);
		const bool isBackPressed = IsButtonTriggered(XBoxController::kSelect, wasBackPressed_);
		if (!commonData_->transition.IsInputLocked()) {
			if (IsKeyTriggered(DIK_ESCAPE) || isBackPressed) {
				BackToSpace();
			} else if (IsKeyTriggered(DIK_R) || isRestartPressed) {
				Restart();
			}
		}

		const Input input = ReadInput(realDeltaTime);
		const float deltaTime = hitStop_ > 0.0f ? realDeltaTime * kHitStopScale : realDeltaTime;
		hitStop_ -= realDeltaTime;

		const Events events = StepGame(deltaTime, input);
		PlayHitStop(events);

		const float speedFeel = std::clamp(std::abs(game_.GetSpeed()) / kFullSpeed, 0.0f, 1.0f);
		camera_.Update(realDeltaTime, game_, events, speedFeel);
		particles_->Update(deltaTime, game_, events, speedFeel, camera_.GetCamera(), computeContext_);
		playerModel_.Update(deltaTime, game_.GetPlayer().GetPose());
		sound_.Update(deltaTime, game_, events, speedFeel);
		hud_.Update(realDeltaTime, game_, events, speedScale_);

#ifdef SH_DEBUG
		if (IsKeyTriggered(DIK_F12)) {
			commonData_->display->RequestScreenshot("RubbleDash/GameScreen");
		}
#endif

		return nullptr;
	}

	Input RubbleDashScene::ReadInput(float deltaTime) {
		Input input;
		// 傾き量を残したいので、スティックを優先する
		input.move = commonData_->keyManager->GetLeftStick();
		if (input.move.Length() <= 0.0f) {
			auto key = commonData_->keyManager->GetKeyStates();
			input.move.x = (key[Key::Right] ? 1.0f : 0.0f) - (key[Key::Left] ? 1.0f : 0.0f);
			input.move.y = (key[Key::Up] ? 1.0f : 0.0f) - (key[Key::Down] ? 1.0f : 0.0f);
			input.move = input.move.Normalize();
		}

		// 時間が止まっている間や、前の弾が飛んでいる間に押しても、取りこぼさない
		const bool isShootPressed = IsButtonTriggered(XBoxController::kA, wasShootPressed_);
		shotBuffer_ = IsKeyTriggered(DIK_SPACE) || isShootPressed ? kShotBufferSeconds : shotBuffer_ - deltaTime;
		input.shoot = shotBuffer_ > 0.0f;

		const bool isSkipPressed = IsButtonTriggered(XBoxController::kY, wasSkipPressed_);
		input.skipTutorial = IsKeyTriggered(DIK_RETURN) || isSkipPressed;

		const float change = ((input_->GetKeyState(DIK_K) & 0x80) ? 1.0f : 0.0f) - ((input_->GetKeyState(DIK_J) & 0x80) ? 1.0f : 0.0f);
		speedScale_ = std::clamp(speedScale_ + change * 0.5f * deltaTime, 0.3f, 4.0f);
		input.speedScale = speedScale_;

		// 画面遷移の間は、操作を受け付けない
		if (commonData_->transition.IsInputLocked()) {
			shotBuffer_ = 0.0f;
			input.move = {};
			input.shoot = false;
			input.skipTutorial = false;
		}
		return input;
	}

	Events RubbleDashScene::StepGame(float deltaTime, Input input) {
		Events total;
		float rest = deltaTime;
		while (rest > 1.0e-5f) {
			const float step = std::min(rest, kStepTime);
			total.Merge(game_.Update(step, input));
			if (total.isShot) {
				input.shoot = false;
				shotBuffer_ = 0.0f;
			}
			input.skipTutorial = false;
			rest -= step;
		}
		return total;
	}

	void RubbleDashScene::PlayHitStop(const Events& events) {
		if (events.isImpact) {
			HitStop(0.02f + 0.07f * std::sqrt(std::clamp(events.power, 0.0f, 1.0f)));
		}
		if (events.isCrash) {
			HitStop(0.16f);
		}
		if (events.isFinished) {
			HitStop(0.4f);
		}
	}

	void RubbleDashScene::HitStop(float seconds) {
		hitStop_ = std::max(hitStop_, seconds);
	}

	bool RubbleDashScene::IsKeyTriggered(int dik) const {
		return (input_->GetKeyState(dik) & 0x80) && !(input_->GetPreKeyState(dik) & 0x80);
	}

	bool RubbleDashScene::IsButtonTriggered(XBoxController button, bool& wasPressed) const {
		const bool isPressed = input_->GetXBoxButtonState(button);
		const bool isTriggered = isPressed && !wasPressed;
		wasPressed = isPressed;
		return isTriggered;
	}

	void RubbleDashScene::Draw() {
		SHEngine::Screen::Display* display = commonData_->display.get();

		// パーティクル。Compute の結果を待ってから描画し、描画が終わるまで次の Compute を待たせる
		{
			auto fence = computeContext_->MiddleExecute();
			directContext_->WaitFenceInCPU(fence);

			DefaultPreDraw();
			particles_->Draw(directContext_);

			fence = directContext_->MiddleExecute();
			computeContext_->WaitFenceInCPU(fence);
		}

		// MiddleExecute でコマンドリストが切り替わるので、クリアせずに設定し直す
		directContext_->SetRenderTarget(display, false);
		playerModel_.Draw(directContext_, camera_.GetCamera());
		display->ToTexture(directContext_);

		postEffectContext_.Begin(display);
		bloomEffect_.Apply(&postEffectContext_);
		postEffectContext_.End();

		// 文字がにじまないよう、Bloom の後に重ねる
		directContext_->SetRenderTarget(display, false);
		hud_.Draw(directContext_);

		imguiManager_.DrawImGui();
		DefaultPostDraw();
	}
}
