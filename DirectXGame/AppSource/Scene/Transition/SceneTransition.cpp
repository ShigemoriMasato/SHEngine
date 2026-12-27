#include "SceneTransition.h"
#include <Scene/IScene.h>
#include <algorithm>
#include <utility>

namespace {
	constexpr float kMaxDeltaTime = 1.0f / 20.0f;	// 読み込みで止まった時間で、演出が飛ぶのを防ぐ
	constexpr float kMinSeconds = 0.001f;
	constexpr int kSettleFrames = 5;
}

bool SceneTransition::Start(std::unique_ptr<ITransition> transition, SceneFactory nextScene) {
	if (IsPlaying() || !transition || !nextScene) {
		return false;
	}
	transition_ = std::move(transition);
	nextScene_ = std::move(nextScene);
	phase_ = Phase::Cover;
	cover_ = 0.0f;
	return true;
}

std::unique_ptr<IScene> SceneTransition::Update(float deltaTime) {
	deltaTime = std::min(deltaTime, kMaxDeltaTime);

	switch (phase_) {
	case Phase::Cover:
		cover_ = std::min(cover_ + deltaTime / std::max(transition_->GetCoverSeconds(), kMinSeconds), 1.0f);
		if (cover_ >= 1.0f) {
			phase_ = Phase::Covered;
		}
		break;
	case Phase::Covered:
		phase_ = Phase::Settle;
		settleFrames_ = kSettleFrames;
		return std::exchange(nextScene_, nullptr)();
	case Phase::Settle:
		if (--settleFrames_ <= 0) {
			phase_ = Phase::Reveal;
		}
		break;
	case Phase::Reveal:
		cover_ = std::max(cover_ - deltaTime / std::max(transition_->GetRevealSeconds(), kMinSeconds), 0.0f);
		if (cover_ <= 0.0f) {
			phase_ = Phase::None;
			transition_.reset();
		}
		break;
	default:
		break;
	}
	return nullptr;
}

void SceneTransition::Draw(PostEffectContext* context, SHEngine::Screen::IDisplay* display) {
	if (!IsPlaying()) {
		return;
	}
	context->Begin(display);
	transition_->Apply(context, cover_);
	context->End();
}
