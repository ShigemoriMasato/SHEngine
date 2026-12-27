#include "GameSound.h"

namespace RubbleDash {

	void GameSound::Initialize() {
		eat_.Load("SE/RubbleDash/Eat.wav");
		shot_.Load("SE/RubbleDash/Shot.wav");
		impact_.Load("SE/RubbleDash/Impact.wav");
		crash_.Load("SE/RubbleDash/Crash.wav");
		pass_.Load("SE/RubbleDash/Pass.wav");
		wind_.Load("SE/RubbleDash/Wind.wav");

		wind_.SetVolume(0.0f);
		wind_.Play({ .loop = true });
	}

	void GameSound::Update(float deltaTime, const Game& game, const Events& events, float speedFeel) {
		eatWait_ -= deltaTime;
		if (events.eaten > 0 && eatWait_ <= 0.0f) {
			// 溜まるほど高い音にする
			eatWait_ = 0.05f;
			eat_.PlayOneShot({ .volume = std::min(0.10f + 0.012f * float(events.eaten), 0.32f), .pitch = 0.7f + 1.3f * game.GetPower() });
		}

		const float power = std::sqrt(std::clamp(events.power, 0.0f, 1.0f));
		if (events.isShot) {
			shot_.PlayOneShot({ .volume = 0.35f + 0.4f * power, .pitch = 1.5f - 0.6f * power });
		}
		if (events.isImpact) {
			impact_.PlayOneShot({ .volume = 0.4f + 0.6f * power, .pitch = 1.4f - 0.7f * power });
		}
		if (events.isDeflected) {
			// 歯が立たない: 低くした拾う音で弾かれる
			eat_.PlayOneShot({ .volume = 0.9f, .pitch = 0.45f });
		}
		if (events.isDrill) {
			// 1層ごとに音を上げ、何層も突き進んでいることを伝える
			impact_.PlayOneShot({ .volume = 0.45f, .pitch = 0.7f + 0.07f * float(game.GetWalls().GetDug()) });
		}
		if (events.isPassed) {
			pass_.PlayOneShot({ .volume = 0.5f, .pitch = 0.9f + 0.03f * float(game.GetLevel()) });
		}
		if (events.isCrash) {
			crash_.PlayOneShot();
		}
		if (events.isFinished) {
			impact_.PlayOneShot({ .volume = 1.0f, .pitch = 0.45f });
			crash_.PlayOneShot({ .volume = 0.7f, .pitch = 0.5f });
		}

		wind_.SetVolume(0.1f + 0.5f * speedFeel);
		wind_.SetPitch(0.6f + speedFeel);
	}
}
