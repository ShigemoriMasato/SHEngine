#pragma once
#include "Game.h"
#include <Assets/Audio/Sound.h>

namespace RubbleDash {

	/// @brief 「突っ切る」の音
	class GameSound {
	public:

		void Initialize();
		/// @param speedFeel 速さの演出の強さ (0~1)
		void Update(float deltaTime, const Game& game, const Events& events, float speedFeel);

	private:

		SHEngine::Sound eat_;
		SHEngine::Sound shot_;
		SHEngine::Sound impact_;
		SHEngine::Sound crash_;
		SHEngine::Sound pass_;
		SHEngine::Sound wind_;

		float eatWait_ = 0.0f;	// 拾う音を続けて鳴らしすぎないための待ち時間
	};
}
