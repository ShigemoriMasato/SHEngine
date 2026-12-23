#include "AreaTriggerSystem.h"
#include <algorithm>
#include <cfloat>
#include <imgui/imgui.h>

namespace {
	const Vector4 kOutsideColor = { 0.35f, 0.2f, 0.5f, 1.0f };	// 影響度 0
	const Vector4 kInsideColor = { 0.85f, 0.5f, 1.0f, 1.0f };	// 影響度 1
	const Vector4 kSelectedColor = { 1.0f, 0.95f, 0.3f, 1.0f };

	Vector4 LerpColor(const Vector4& a, const Vector4& b, float t) {
		return { a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t, a.z + (b.z - a.z) * t, a.w + (b.w - a.w) * t };
	}
}

void AreaTriggerSystem::Initialize(const ModelData* dotModel, const Vector3* targetPosition) {
	targetPosition_ = targetPosition;
	lineRenderer_.Initialize(dotModel);

	// 読み込めなければ空のまま
	AreaTriggerFile::Load(volumes_);
}

bool AreaTriggerSystem::RegisterTrigger(const std::string& name) {
	if (name.empty() || FindTrigger(name)) {
		return false;
	}
	Trigger trigger;
	trigger.name = name;
	triggers_.push_back(std::move(trigger));
	return true;
}

bool AreaTriggerSystem::RegisterTrigger(const std::string& name, const AreaShape& defaultShape) {
	const bool result = RegisterTrigger(name);
	const bool hasVolume = std::any_of(volumes_.begin(), volumes_.end(),
		[&name](const AreaTriggerVolume& volume) { return volume.trigger == name; });
	if (!name.empty() && !hasVolume) {
		AreaTriggerVolume volume;
		volume.trigger = name;
		volume.shape = defaultShape.Clone();
		volume.Validate();
		volumes_.push_back(std::move(volume));
	}
	return result;
}

void AreaTriggerSystem::Update() {
	if (!targetPosition_) {
		return;
	}
	const Vector3& position = *targetPosition_;

	for (Trigger& trigger : triggers_) {
		trigger.wasInside = trigger.inside;
		trigger.influence = 0.0f;
		for (const AreaTriggerVolume& volume : volumes_) {
			if (volume.trigger == trigger.name) {
				trigger.influence = std::max(trigger.influence, volume.GetInfluence(position));
			}
		}
		// 影響度が 1 になるのは形状の内側だけ
		trigger.inside = trigger.influence >= 1.0f;
	}
}

float AreaTriggerSystem::GetInfluence(std::string_view name) const {
	const Trigger* trigger = FindTrigger(name);
	return trigger ? trigger->influence : 0.0f;
}

bool AreaTriggerSystem::IsInside(std::string_view name) const {
	const Trigger* trigger = FindTrigger(name);
	return trigger && trigger->inside;
}

bool AreaTriggerSystem::IsEntered(std::string_view name) const {
	const Trigger* trigger = FindTrigger(name);
	return trigger && trigger->inside && !trigger->wasInside;
}

bool AreaTriggerSystem::IsExited(std::string_view name) const {
	const Trigger* trigger = FindTrigger(name);
	return trigger && !trigger->inside && trigger->wasInside;
}

void AreaTriggerSystem::UpdateRenderer() {
	lineRenderer_.Begin();
	if (showVolumes_ && targetPosition_) {
		for (int i = 0; i < static_cast<int>(volumes_.size()); ++i) {
			const AreaTriggerVolume& volume = volumes_[i];
			if (!showOtherTriggers_ && volume.trigger != triggerSelector_.GetCurrent()) {
				continue;
			}
			// 影響度が上がるほど明るくする
			const Vector4 color = i == selected_
				? kSelectedColor
				: LerpColor(kOutsideColor, kInsideColor, volume.GetInfluence(*targetPosition_));
			lineRenderer_.AddShape(*volume.shape, color);
		}
	}
	lineRenderer_.End();
}

void AreaTriggerSystem::Draw(DCC* dcc, const Camera* camera) {
	lineRenderer_.Draw(dcc, camera);
}

void AreaTriggerSystem::DrawEditorImGui() {
#ifdef USE_IMGUI
	// ================- トリガー -================
	std::vector<std::string> triggerNames;
	for (const Trigger& trigger : triggers_) {
		triggerNames.push_back(trigger.name);
	}
	std::vector<std::string> usedTriggers;
	for (const AreaTriggerVolume& volume : volumes_) {
		usedTriggers.push_back(volume.trigger);
	}
	ImGui::SetNextItemWidth(200.0f);
	if (triggerSelector_.DrawImGui("Trigger", triggerNames, usedTriggers)) {
		selected_ = -1;
	}
	if (const Trigger* trigger = FindTrigger(triggerSelector_.GetCurrent())) {
		ImGui::ProgressBar(trigger->influence, ImVec2(200.0f, 0.0f));
		ImGui::SameLine();
		ImGui::TextUnformatted(trigger->inside ? "Influence (inside)" : "Influence");
	}

	// ================- 一覧 -================
	// 編集中のトリガーに属するものだけを出す。番号はトリガー内で振る
	ImGui::SeparatorText("Volumes");
	if (ImGui::BeginListBox("##Volumes", ImVec2(-FLT_MIN, 8.0f * ImGui::GetTextLineHeightWithSpacing()))) {
		int number = 0;
		for (int i = 0; i < static_cast<int>(volumes_.size()); ++i) {
			const AreaTriggerVolume& volume = volumes_[i];
			if (volume.trigger != triggerSelector_.GetCurrent()) {
				continue;
			}
			const std::string label = std::to_string(number++) + ": " + volume.shape->GetTypeName() + "##" + std::to_string(i);
			if (ImGui::Selectable(label.c_str(), selected_ == i)) {
				selected_ = i;
			}
		}
		ImGui::EndListBox();
	}

	// ================- 追加 -================
	// 形状は追加するときに選び、あとから変えない
	const std::vector<const char*>& typeNames = AreaShapeFactory::GetTypeNames();
	addTypeIndex_ = std::clamp(addTypeIndex_, 0, static_cast<int>(typeNames.size()) - 1);
	ImGui::SetNextItemWidth(120.0f);
	ImGui::Combo("##AddType", &addTypeIndex_, typeNames.data(), static_cast<int>(typeNames.size()));
	ImGui::SameLine();
	if (ImGui::Button("Add")) {
		AreaTriggerVolume volume;
		volume.shape = AreaShapeFactory::Create(typeNames[addTypeIndex_]);
		volume.trigger = triggerSelector_.GetCurrent();
		if (IsValidSelection()) {
			// フェード距離は選択中のものを引き継ぐ
			volume.fadeDistance = volumes_[selected_].fadeDistance;
		}
		AddVolume(std::move(volume));
	}
	ImGui::SetItemTooltip("Add the chosen shape to the current trigger at the player position");

	if (IsValidSelection()) {
		ImGui::SameLine();
		if (ImGui::Button("Duplicate")) {
			AddVolume(volumes_[selected_]);
		}
		ImGui::SetItemTooltip("Copy the selected volume to the player position");
		ImGui::SameLine();
		if (ImGui::Button("Delete")) {
			volumes_.erase(volumes_.begin() + selected_);
			selected_ = -1;
		}
	}

	// ================- 選択中 -================
	if (IsValidSelection()) {
		AreaTriggerVolume& volume = volumes_[selected_];
		ImGui::SeparatorText((std::string("Selected : ") + volume.shape->GetTypeName()).c_str());
		ImGui::PushID(selected_);

		// トリガー
		triggerSelector_.DrawMoveToImGui("Move To Trigger", triggerNames, volume.trigger);

		// フェード距離・形状
		bool changed = ImGui::DragFloat("Fade Distance", &volume.fadeDistance, 0.1f, 0.0f, AreaTriggerVolume::kMaxFadeDistance);
		ImGui::SetItemTooltip("Distance outside the shape over which the influence falls from 1 to 0");
		changed |= volume.shape->DrawImGui();
		if (changed) {
			volume.Validate();
		}
		if (ImGui::Button("Move To Player") && targetPosition_) {
			volume.shape->SetPivot(*targetPosition_);
		}

		// ギズモ
		gizmo_.DrawOptionImGui(*volume.shape);
		ImGui::PopID();
	}

	// ================- 表示 -================
	ImGui::SeparatorText("View");
	ImGui::Checkbox("Show Volumes", &showVolumes_);
	ImGui::SameLine();
	ImGui::Checkbox("Show Other Triggers", &showOtherTriggers_);
	ImGui::Text("Dots: %u / %u", lineRenderer_.GetDotCount(), AreaLineRenderer::kMaxInstanceCount);

	// ================- 保存 -================
	ImGui::SeparatorText("File");
	if (ImGui::Button("Save")) {
		Save();
	}
	ImGui::SameLine();
	if (ImGui::Button("Reload")) {
		std::vector<AreaTriggerVolume> loaded;
		if (AreaTriggerFile::Load(loaded)) {
			volumes_ = std::move(loaded);
			selected_ = -1;
		}
	}
#endif
}

void AreaTriggerSystem::DrawGizmo(const Camera* camera) {
	if (IsValidSelection()) {
		gizmo_.Manipulate(*volumes_[selected_].shape, camera, "AreaTriggerSystem");
	}
}

void AreaTriggerSystem::Save() const {
	AreaTriggerFile::Save(volumes_);
}

// ================================================================
// private
// ================================================================

const AreaTriggerSystem::Trigger* AreaTriggerSystem::FindTrigger(std::string_view name) const {
	for (const Trigger& trigger : triggers_) {
		if (trigger.name == name) {
			return &trigger;
		}
	}
	return nullptr;
}

bool AreaTriggerSystem::IsValidSelection() const {
	return selected_ >= 0 && selected_ < static_cast<int>(volumes_.size());
}

void AreaTriggerSystem::AddVolume(AreaTriggerVolume volume) {
	if (!volume.shape) {
		return;
	}
	volume.Validate();
	if (targetPosition_) {
		volume.shape->SetPivot(*targetPosition_);
	}
	volumes_.push_back(std::move(volume));
	selected_ = static_cast<int>(volumes_.size()) - 1;
}
