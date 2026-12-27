#include "Tutorial.h"

namespace RubbleDash {

	namespace {
		constexpr float kLookSeconds = 3.2f;
		constexpr float kReturnSeconds = 2.4f;
		constexpr float kChargeSpeed = 80.0f;
		constexpr float kChargeDistance = 170.0f;	// 見せ終わるときの、赤い壁までの距離
	}

	void Tutorial::Start(float bossHome) {
		bossHome_ = bossHome;
		SetStep(Step::Collect);
	}

	void Tutorial::SetStep(Step step) {
		step_ = step;
		time_ = 0.0f;
	}

	void Tutorial::Fling(float bossZ) {
		returnLength_ = bossHome_ - bossZ;
		SetStep(Step::Flung);
	}

	Tutorial::Order Tutorial::Update(float deltaTime, const Situation& situation, const Tuning& tuning) {
		time_ += deltaTime;
		Order order;
		switch (step_) {
		case Step::Collect:
			// 集め終わるまで、壁は近づかない
			order.speed = tuning.speed;
			order.movesWalls = false;
			if (situation.mass >= tuning.lessonMass) {
				SetStep(Step::Shoot);
			}
			break;

		case Step::Shoot:
			order.speed = tuning.speed;
			if (situation.wallEnd < -1.0f) {
				order.isWallPassed = true;
				SetStep(Step::Look);
			} else if (!situation.isWallOpen) {
				// 穴の正面に来るまで待つ
				order.speed *= Smooth(tuning.lessonWait, tuning.lessonWait + 45.0f, situation.wallZ);
			}
			break;

		case Step::Look:
			// 見せ終わるころに、赤い壁の少し手前へ着く
			order.speed = std::clamp((situation.bossZ - kChargeDistance) / std::max(kLookSeconds - time_, 0.1f), 5.0f, 120.0f);
			if (time_ >= kLookSeconds) {
				SetStep(Step::Charge);
			}
			break;

		case Step::Charge:
			order.speed = kChargeSpeed;
			if (situation.bossZ <= situation.bossTouchZ) {
				order.speed = 0.0f;
				order.shouldFling = true;
			}
			break;

		case Step::Flung:
			if (time_ >= kReturnSeconds) {
				order.isFinished = true;
				SetStep(Step::Done);
			} else {
				order.speed = GetFlungSpeed(deltaTime);
			}
			break;

		case Step::Done:
			break;
		}
		return order;
	}

	float Tutorial::GetFlungSpeed(float deltaTime) const {
		// 始めは激しく、だんだんゆっくり元の場所へ
		const float before = 1.0f - std::max(time_ - deltaTime, 0.0f) / kReturnSeconds;
		const float after = std::max(1.0f - time_ / kReturnSeconds, 0.0f);
		return -returnLength_ * (before * before * before - after * after * after) / deltaTime;
	}

	float Tutorial::GetReturn() const {
		if (step_ == Step::Done) {
			return 1.0f;
		}
		return step_ == Step::Flung ? std::min(time_ / kReturnSeconds, 1.0f) : 0.0f;
	}

	float Tutorial::GetSideView() const {
		if (step_ != Step::Look) {
			return 0.0f;
		}
		return Smooth(0.0f, 0.9f, time_) * (1.0f - Smooth(2.1f, kLookSeconds, time_));
	}

	float Tutorial::GetWallRise() const {
		if (step_ == Step::Collect || step_ == Step::Done) {
			return 0.0f;
		}
		return step_ == Step::Shoot ? Smooth(0.0f, 0.8f, time_) : 1.0f;
	}
}
