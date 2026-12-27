#include "GameCamera.h"
#include <Utility/MyMath.h>

namespace RubbleDash {

	namespace {
		constexpr float kPi = 3.14159265f;
		constexpr float kBaseFov = 58.0f;
		constexpr float kSpeedFov = 24.0f;		// 速さで広がる視野 [度]
		constexpr float kKickFov = 14.0f;		// 撃った瞬間・壁を抜けた瞬間に広がる視野 [度]
		constexpr float kBank = 0.13f;			// 横移動で傾く量 [ラジアン]
		constexpr float kSpeedShake = 0.05f;	// 最高速での細かい揺れ [m]
		constexpr float kShakeScale = 0.45f;	// 揺れの強さ 1 あたりのずれ [m]
		constexpr float kNearClip = 0.3f;
		constexpr float kFarClip = 1200.0f;

		float Lerp(float a, float b, float t) { return a + (b - a) * t; }
	}

	void GameCamera::Initialize(const Vector2& screenSize) {
		screenSize_ = screenSize;
	}

	void GameCamera::Snap(const Game& game) {
		kick_ = 0.0f;
		shakeSeconds_ = 0.0f;
		Follow(0.0f, game, 0.0f, true);
	}

	void GameCamera::Update(float deltaTime, const Game& game, const Events& events, float speedFeel) {
		PlayEvents(events);
		Follow(deltaTime, game, speedFeel, false);
	}

	void GameCamera::PlayEvents(const Events& events) {
		const float power = std::sqrt(std::clamp(events.power, 0.0f, 1.0f));
		if (events.isShot) {
			kick_ = 0.3f + 0.5f * power;
			Shake(0.08f + 0.2f * power, 0.2f);
		}
		if (events.isImpact) {
			Shake(0.2f + 0.8f * power, 0.25f + 0.35f * power);
		}
		if (events.isDrill) {
			Shake(0.5f, 0.2f);
		}
		if (events.isPassed) {
			kick_ = std::max(kick_, 0.8f);
		}
		if (events.isCrash) {
			kick_ = 0.0f;
			Shake(1.6f, 0.6f);
		}
		if (events.isFinished) {
			Shake(1.8f, 1.2f);
		}
	}

	void GameCamera::Shake(float strength, float seconds) {
		// 弱い揺れで、続いている強い揺れを消さない
		const float current = shakeSeconds_ > 0.0f ? shakeStrength_ * std::max(1.0f - shakeTime_ / shakeSeconds_, 0.0f) : 0.0f;
		if (strength < current) {
			return;
		}
		shakeStrength_ = strength;
		shakeSeconds_ = seconds;
		shakeTime_ = 0.0f;
	}

	void GameCamera::Follow(float deltaTime, const Game& game, float speedFeel, bool isSnap) {
		const bool isClear = game.GetPhase() == Game::Phase::Clear;
		const Vector3& player = game.GetPlayer().GetPosition();
		auto approach = [&](float sharpness) { return isSnap ? 1.0f : 1.0f - std::exp(-sharpness * deltaTime); };

		time_ += deltaTime;
		const float speed = isClear ? 0.0f : speedFeel * speedFeel;
		look_.x += (player.x - look_.x) * approach(9.0f);
		look_.y += (player.y - look_.y) * approach(9.0f);
		zoom_ += ((isClear ? 0.0f : std::sqrt(game.GetPower())) - zoom_) * approach(4.0f);
		kick_ *= std::exp(-4.5f * deltaTime);
		fov_ += (kBaseFov + kSpeedFov * speed - fov_) * approach(4.0f);
		const float bank = isClear ? 0.0f : -game.GetPlayer().GetVelocity().x / game.GetTuning().moveSpeed * kBank;
		bank_ += (bank - bank_) * approach(4.0f);
		// クリアしたら、空の渦巻きを見上げる
		pitch_ += ((isClear ? -0.27f : 0.05f) - pitch_) * approach(1.6f);

		const float tremble = kSpeedShake * speed;
		Vector3 eye = {
			look_.x * 0.9f + tremble * std::sin(time_ * 71.0f),
			look_.y * 0.92f + 2.9f + 1.6f * zoom_ + tremble * std::sin(time_ * 83.0f + 1.7f),
			-12.0f - 5.0f * zoom_
		};
		float pitch = pitch_;
		float yaw = 0.0f;
		float roll = bank_;

		// 赤い壁の角へ回り込んで厚みを見せ、いつもの視点へ戻る
		if (const float side = game.GetTutorial().GetSideView(); side > 0.0f) {
			const float bossZ = game.GetWalls().GetBoss().z;
			const Vector3 target = {
				Lerp(eye.x, 75.0f, side),
				Lerp(eye.y - 5.0f, 62.0f, side),
				Lerp(eye.z + 100.0f, bossZ + 42.0f, side)
			};
			eye = { Lerp(eye.x, 185.0f, side), Lerp(eye.y, 125.0f, side), Lerp(eye.z, bossZ - 45.0f, side) };
			const Vector3 to = target - eye;
			pitch = std::atan2(-to.y, std::sqrt(to.x * to.x + to.z * to.z));
			yaw = std::atan2(to.x, to.z);
			roll = 0.0f;
		}

		// 左手系・行ベクトル規約のビュー行列
		const float cosPitch = std::cos(pitch);
		const Vector3 forward = { std::sin(yaw) * cosPitch, -std::sin(pitch), std::cos(yaw) * cosPitch };
		const Vector3 flatRight = { std::cos(yaw), 0.0f, -std::sin(yaw) };
		const Vector3 flatUp = MyMath::cross(forward, flatRight);
		const Vector3 right = flatRight * std::cos(roll) + flatUp * std::sin(roll);
		const Vector3 up = flatUp * std::cos(roll) - flatRight * std::sin(roll);

		if (shakeSeconds_ > 0.0f && shakeTime_ < shakeSeconds_) {
			shakeTime_ += deltaTime;
			const float amount = shakeStrength_ * std::max(1.0f - shakeTime_ / shakeSeconds_, 0.0f) * kShakeScale;
			eye += right * (std::sin(time_ * 97.0f) * amount) + up * (std::sin(time_ * 121.0f + 2.0f) * amount);
		}

		const Matrix4x4 view = {
			right.x, up.x, forward.x, 0.0f,
			right.y, up.y, forward.y, 0.0f,
			right.z, up.z, forward.z, 0.0f,
			-MyMath::dot(right, eye), -MyMath::dot(up, eye), -MyMath::dot(forward, eye), 1.0f
		};

		PerspectiveFovDesc desc;
		desc.SetValue(screenSize_.x, screenSize_.y, (fov_ + kKickFov * kick_) * kPi / 180.0f, kNearClip, kFarClip);
		camera_.SetProjectionMatrix(desc);
		// SetTransform は行列しか更新しないので、GetPosition 用に位置も渡す
		camera_.SetPosition(eye);
		camera_.SetTransform(view);
		camera_.MakeMatrix();
	}
}
