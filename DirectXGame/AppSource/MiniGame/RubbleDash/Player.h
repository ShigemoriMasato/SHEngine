#pragma once
#include "Tuning.h"
#include <Common/Player/PlayerModel.h>
#include <Utility/Vector.h>

namespace RubbleDash {

	/// @brief 「突っ切る」のプレイヤー。画面内を上下左右に動くだけで、壁や瓦礫のことは知らない
	class Player {
	public:

		void Reset();

		/// @param move x:右が正 y:上が正。長さ0~1
		void Update(float deltaTime, const Vector2& move, const Tuning& tuning);
		/// @brief target (XY) へ引き寄せる
		void PullTo(const Vector2& target, float deltaTime);
		/// @brief 弾かれている間は true にする
		void SetStunned(bool isStunned) { isStunned_ = isStunned; }

		const Vector3& GetPosition() const { return position_; }
		const Vector3& GetVelocity() const { return velocity_; }
		/// @brief PlayerModel に渡す今の状態
		PlayerPose GetPose() const;

	private:

		Vector3 position_;
		Vector3 velocity_;
		bool isStunned_ = false;
	};
}
