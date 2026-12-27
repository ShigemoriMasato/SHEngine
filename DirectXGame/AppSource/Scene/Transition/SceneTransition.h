#pragma once
#include "ITransition.h"
#include <cstdint>
#include <functional>
#include <memory>

class IScene;

/// @brief 画面遷移の管理。画面を隠し、次のシーンに入れ替え、また見せる。
/// 2つのシーンをまたぐので、CommonData が持つ。使う側は Start を呼ぶだけでよい
///
///   transition->Start(std::make_unique<FadeTransition>(), [] { return std::make_unique<SpaceScene>(); });
///
/// シーンの入れ替えは SceneManager が、描画は IScene::DefaultPostDraw が行う
class SceneTransition {
public:

	/// @brief 次のシーンの作り方。画面を隠しきってから呼ぶ
	using SceneFactory = std::function<std::unique_ptr<IScene>()>;

	/// @return 既に遷移の途中なら、何もせず false
	bool Start(std::unique_ptr<ITransition> transition, SceneFactory nextScene);

	/// @brief 1フレーム進める。SceneManager が、シーンの Update の後に呼ぶ
	/// @return 入れ替える瞬間だけ、次のシーンを返す
	std::unique_ptr<IScene> Update(float deltaTime);

	/// @brief 画面にかける。遷移していなければ何もしない
	void Draw(PostEffectContext* context, SHEngine::Screen::IDisplay* display);

	bool IsPlaying() const { return phase_ != Phase::None; }
	/// @brief 操作を止めておくか。始まってから、次のシーンが見え始めるまで
	bool IsInputLocked() const { return phase_ != Phase::None && phase_ != Phase::Reveal; }

private:

	enum class Phase : uint8_t {
		None,
		Cover,		// 隠している途中
		Covered,	// 隠しきった。この画面を1度出してから、シーンを入れ替える
		Settle,		// 入れ替えた直後。読み込みで止まった影響が抜けるまで、隠したままにする
		Reveal,		// 見せている途中
	};

	std::unique_ptr<ITransition> transition_;
	SceneFactory nextScene_;
	Phase phase_ = Phase::None;
	float cover_ = 0.0f;		// 隠した割合 (0~1)
	int settleFrames_ = 0;
};
