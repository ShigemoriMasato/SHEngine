#pragma once
#include <Render/PostEffect/PostEffectContext.h>

/// @brief 画面遷移の見た目の基底クラス。「どれだけ画面を隠すか」を受け取って描くだけで、シーンのことは知らない。
/// 種類を増やすときは、これを継承して SceneTransition::Start に渡す
class ITransition {
public:

	/// @param coverSeconds 隠しきるまでの秒数
	/// @param revealSeconds 隠した状態から、全部見えるまでの秒数
	ITransition(float coverSeconds, float revealSeconds) : coverSeconds_(coverSeconds), revealSeconds_(revealSeconds) {}
	virtual ~ITransition() = default;

	/// @brief 画面にかける。使い方は IPostEffect::Apply と同じ
	/// @param cover 隠した割合。0 なら何も隠さず、1 なら元の画面がまったく見えないこと
	virtual void Apply(PostEffectContext* context, float cover) = 0;

	float GetCoverSeconds() const { return coverSeconds_; }
	float GetRevealSeconds() const { return revealSeconds_; }

private:

	float coverSeconds_ = 0.0f;
	float revealSeconds_ = 0.0f;
};
