#include "Player.h"
#include <algorithm>
#include <cmath>

namespace RubbleDash {

	namespace {
		constexpr Vector3 kStartPosition = { 0.0f, 8.0f, 0.0f };
		constexpr float kDrawRadius = 0.75f;
		constexpr float kPullSharpness = 6.0f;
	}

	void Player::Reset() {
		position_ = kStartPosition;
		velocity_ = {};
		isStunned_ = false;
	}

	void Player::Update(float deltaTime, const Vector2& move, const Tuning& tuning) {
		const float t = 1.0f - std::exp(-tuning.moveSharpness * deltaTime);
		velocity_.x += (move.x * tuning.moveSpeed - velocity_.x) * t;
		velocity_.y += (move.y * tuning.moveSpeed - velocity_.y) * t;
		position_.x = std::clamp(position_.x + velocity_.x * deltaTime, -tuning.halfWidth, tuning.halfWidth);
		position_.y = std::clamp(position_.y + velocity_.y * deltaTime, tuning.floor, tuning.ceiling);
	}

	void Player::PullTo(const Vector2& target, float deltaTime) {
		const float t = 1.0f - std::exp(-kPullSharpness * deltaTime);
		position_.x += (target.x - position_.x) * t;
		position_.y += (target.y - position_.y) * t;
	}

	PlayerPose Player::GetPose() const {
		PlayerPose pose;
		pose.position = position_;
		pose.velocity = velocity_;
		pose.radius = kDrawRadius;
		pose.state = isStunned_ ? PlayerModel::State::Stunned : PlayerModel::State::Normal;
		return pose;
	}
}
