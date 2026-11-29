#include "SampleZoneEvent.h"
#include <Space/SpaceGame/Player/SpacePlayer.h>
#include <Space/SpaceGame/SpaceInput.h>
#include <Space/SpaceGame/Zone/SpaceZoneLayout.h>
#include <imgui/imgui.h>

void SampleZoneEvent::Initialize(ZoneContext& context) {
	context_ = &context;
	elapsed_ = 0.0f;
	finishRequested_ = false;
}

ZoneEventResult SampleZoneEvent::Update(float deltaTime) {
	elapsed_ += deltaTime;

	if (finishRequested_ || context_->input->interact) {
		return ZoneEventResult::Finish;
	}
	if (!context_->layout->Contains(context_->player->GetPosition())) {
		return ZoneEventResult::Finish;
	}
	return ZoneEventResult::Continue;
}

void SampleZoneEvent::DrawImGui() {
#ifdef USE_IMGUI
	ImGui::Begin("Zone Event");
	ImGui::Text("Zone   : %s", context_->zoneName->c_str());
	ImGui::Text("Elapsed: %.2f", elapsed_);
	if (ImGui::Button("Finish")) {
		finishRequested_ = true;
	}
	ImGui::SameLine();
	if (ImGui::Button("Destroy Zone")) {
		context_->requestDestroy();
	}
	ImGui::End();
#endif
}
