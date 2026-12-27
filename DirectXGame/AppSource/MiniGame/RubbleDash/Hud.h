#pragma once
#include "Game.h"
#include <Render/Font/Text.h>
#include <Render/Renderer.h>
#include <SHEngine.h>
#include <memory>
#include <string>
#include <vector>

namespace RubbleDash {

	/// @brief 画面に重ねる表示。赤い壁までのゲージと、操作・チュートリアルの案内
	class Hud {
	public:

		void Initialize(SHEngine::Engine* engine);
		void Reset();
		/// @param speedScale 流れる速さの倍率。1 でなければ画面に出す
		void Update(float deltaTime, const Game& game, const Events& events, float speedScale);
		/// @brief ポストエフェクトの後に呼ぶ
		void Draw(DCC* dcc);

	private:

		/// @brief HudRect.VS.hlsl の Rect と同じ並び。1280x720 の画面での位置と大きさ
		struct Rect {
			Vector2 min;
			Vector2 size;
			Vector4 color;
		};
		static_assert(sizeof(Rect) == 32, "HudRect.VS.hlsl の Rect と合わせる");

		void AddGauge(const Game& game);
		void AddLesson(const Game& game);

		void AddRect(float x, float y, float width, float height, const Vector4& color);
		/// @param x 左端
		void AddText(const std::wstring& text, float x, float y, float size, const Vector4& color);
		/// @brief 画面の横の中央に置く
		void AddCenterText(const std::wstring& text, float y, float size, const Vector4& color);
		/// @brief 背景付きで、画面の横の中央に置く
		void AddMessage(const std::wstring& text, float y, float size, const Vector4& color);
		float MeasureText(const std::wstring& text, float size) const;

		SHEngine::FontLoader* fontLoader_ = nullptr;
		Camera camera_;

		SHEngine::BufferContainer container_;
		SHEngine::GPUBuffer* rectBuffer_ = nullptr;
		std::unique_ptr<SHEngine::Renderer> rectRenderer_;
		std::vector<Rect> rects_;

		std::vector<std::unique_ptr<SHEngine::Text>> texts_;
		size_t textCount_ = 0;		// このフレームに使っている数

		float time_ = 0.0f;
		float warnTime_ = 0.0f;		// 足りずに弾かれたとき、ゲージを赤く光らせる残り時間
		float gainTime_ = 0.0f;		// 増えた数を出しておく残り時間
		int gain_ = 0;
	};
}
