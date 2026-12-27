#pragma once
#include "Game.h"
#include <Camera/Camera.h>

namespace RubbleDash {

	/// @brief 「突っ切る」のカメラ。プレイヤーを後ろから追い、速さに合わせて視野を広げる
	class GameCamera {
	public:

		void Initialize(const Vector2& screenSize);
		/// @brief 演出を消し、今のプレイヤーの後ろへ置く
		void Snap(const Game& game);
		/// @param speedFeel 速さの演出の強さ (0~1)
		void Update(float deltaTime, const Game& game, const Events& events, float speedFeel);

		const Camera* GetCamera() const { return &camera_; }

	private:

		void PlayEvents(const Events& events);
		void Shake(float strength, float seconds);
		void Follow(float deltaTime, const Game& game, float speedFeel, bool isSnap);

		Camera camera_;
		Vector2 screenSize_;

		Vector2 look_;				// 追いかけている位置
		float time_ = 0.0f;
		float zoom_ = 0.0f;			// 溜めた量に合わせて引く割合
		float fov_ = 0.0f;			// 視野 [度]
		float kick_ = 0.0f;			// 撃った・抜けた瞬間に視野を広げる強さ
		float bank_ = 0.0f;			// 傾き [ラジアン]
		float pitch_ = 0.0f;		// 正で下を向く [ラジアン]
		float shakeStrength_ = 0.0f;
		float shakeSeconds_ = 0.0f;
		float shakeTime_ = 0.0f;
	};
}
