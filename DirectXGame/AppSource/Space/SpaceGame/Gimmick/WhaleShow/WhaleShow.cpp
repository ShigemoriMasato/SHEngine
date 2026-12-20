#include "WhaleShow.h"
#include <Assets/Model/ModelManager.h>
#include <Space/SpaceGame/Common/AreaTriggerNames.h>
#include <Space/SpaceGame/Common/InteractAreaNames.h>
#include <imgui/imgui.h>

WhaleShow::WhaleShow(SHEngine::BufferContainer* container, AreaTriggerSystem* areaTrigger, InteractAreaSystem* interactArea)
	: areaTrigger_(areaTrigger)
	, interactArea_(interactArea)
	, sea_(container->CreateChild("Sea"))
	, whale_(container->CreateChild("Whale")) {}

void WhaleShow::Initialize(SHEngine::ModelManager* modelManager) {
	sea_.Initialize(modelManager->GetModelData(SHEngine::TestModel::Sphere));
	whale_.Initialize(modelManager);
}

WhaleShow::Event WhaleShow::Update(float deltaTime) {
	if (interactArea_->IsInteracted(InteractAreaName::kWhale)) {
		if (whale_.IsPlaying()) {
			whale_.Stop(sea_.GetOcean());
		} else {
			whale_.Start(sea_.GetOcean());
		}
	}

	sea_.SetParentMatrix(interactArea_->GetMatrix(InteractAreaName::kWhale));
	// 途中でエリアから出ても、クジラが潜り終わるまでは海を残す
	sea_.Update(deltaTime, whale_.IsPlaying() || areaTrigger_->IsInside(AreaTriggerName::kWhale));
	whale_.SetParentMatrix(sea_.GetWorldMatrix());
	const Event event = whale_.Update(deltaTime, sea_.GetOcean());

	// 再生中は枯れて見せる。潜り終わるか、消されたら元に戻る
	interactArea_->SetState(InteractAreaName::kWhale, whale_.IsPlaying()
		? InteractAreaSystem::State::WaitInitialize : InteractAreaSystem::State::Active);
	return event;
}

void WhaleShow::Draw(DCC* dcc, const Camera* camera) {
	sea_.Draw(dcc, camera);
	whale_.Draw(dcc, camera);
}

void WhaleShow::SaveData() const {
	sea_.SaveData();
	whale_.SaveData();
}

void WhaleShow::DrawImGui() {
#ifdef USE_IMGUI
	if (ImGui::Button("クジラを出す")) {
		whale_.Start(sea_.GetOcean());
	}
	ImGui::SetItemTooltip("インタラクトしたときと同じ。再生中に押すと最初から");
	ImGui::SameLine();
	ImGui::Text("エリア: %s  /  %s", areaTrigger_->IsInside(AreaTriggerName::kWhale) ? "中" : "外",
		whale_.IsPlaying() ? "再生中" : "待機中");

	if (ImGui::CollapsingHeader("クジラ", ImGuiTreeNodeFlags_DefaultOpen)) {
		ImGui::PushID("Whale");
		whale_.DrawImGui();
		ImGui::PopID();
	}
	if (ImGui::CollapsingHeader("海と飛沫")) {
		ImGui::PushID("Sea");
		sea_.DrawImGui();
		ImGui::PopID();
	}
#endif
}
