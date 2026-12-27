#include "RubbleDashGate.h"
#include <AreaTrigger/AreaTriggerSystem.h>
#include <MiniGame/RubbleDash/RubbleDashScene.h>
#include <Scene/Transition/FadeTransition.h>
#include <Scene/Transition/SceneTransition.h>
#include <Space/SpaceGame/Common/AreaTriggerNames.h>
#include <Space/SpaceGame/Common/InteractAreaNames.h>
#include <Utility/Operator.h>

namespace {
	// 既定の配置(底の中心, 半径, 高さ)。Editorで保存した配置があればそちらを使う
	const CylinderShape kDefaultArea({ -40.0f, -5.5f, 296.0f }, 8.5f, 14.5f);
	const CylinderShape kDefaultTrigger({ -40.0f, -8.0f, 296.0f }, 48.0f, 30.0f);
}

RubbleDashGate::RubbleDashGate(SHEngine::BufferContainer* container, AreaTriggerSystem* areaTrigger, ICC* icc)
	: areaTrigger_(areaTrigger)
	, miniature_(container, icc) {
	areaTrigger_->RegisterTrigger(AreaTriggerName::kRubbleDash, kDefaultTrigger);
}

void RubbleDashGate::OnInitialize(const GimmickInitContext& context) {
	area_.Register(context.interactArea, InteractAreaName::kRubbleDash, kDefaultArea);
	transition_ = context.transition;
	miniature_.Reset();
}

void RubbleDashGate::OnInteract([[maybe_unused]] const GimmickUpdateContext& context) {
	const bool isStarted = transition_->Start(std::make_unique<FadeTransition>(),
		[] { return std::make_unique<RubbleDash::RubbleDashScene>(); });
	if (isStarted) {
		area_.SetAcceptInput(false);
	}
}

void RubbleDashGate::OnUpdate(const GimmickUpdateContext& context) {
	const Vector3 origin = Vector3{ 0.0f, 0.0f, 0.0f } * area_.GetMatrix();
	miniature_.Update(context.deltaTime, origin, areaTrigger_->IsInside(AreaTriggerName::kRubbleDash));
}
