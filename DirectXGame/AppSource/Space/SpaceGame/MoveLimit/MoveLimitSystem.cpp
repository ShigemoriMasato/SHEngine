#include "MoveLimitSystem.h"
#include <Space/SpaceGame/Common/GameMath.h>
#include <Space/SpaceGame/Player/SpacePlayer.h>
#include <algorithm>
#include <cfloat>
#include <imgui/imgui.h>

namespace {
	constexpr float kEpsilonSq = 1.0e-8f;

	const Vector4 kInsideColor = { 0.2f, 0.85f, 1.0f, 1.0f };	// KeepInside
	const Vector4 kOutsideColor = { 1.0f, 0.35f, 0.25f, 1.0f };	// KeepOutside
	const Vector4 kSelectedColor = { 1.0f, 0.95f, 0.3f, 1.0f };
	constexpr float kDisabledScale = 0.25f;						// 無効なグループの色に掛ける値

	Vector4 Scale(const Vector4& color, float scale) {
		return { color.x * scale, color.y * scale, color.z * scale, color.w };
	}

	float DistanceSq(const Vector3& a, const Vector3& b) {
		const Vector3 d = a - b;
		return GameMath::Dot(d, d);
	}
}

void MoveLimitSystem::Initialize(const ModelData* dotModel, const SpacePlayer* player) {
	player_ = player;
	lineRenderer_.Initialize(dotModel);

	// 読み込めなければ空のまま
	MoveLimitFile::Load(volumes_);
}

bool MoveLimitSystem::RegisterGroup(const std::string& name, bool defaultEnabled) {
	if (name.empty() || FindGroup(name)) {
		return false;
	}
	groups_.push_back({ name, defaultEnabled, defaultEnabled });
	return true;
}

bool MoveLimitSystem::SetGroupEnabled(std::string_view name, bool enabled) {
	Group* group = FindGroup(name);
	if (!group) {
		return false;
	}
	group->enabled = enabled;
	return true;
}

bool MoveLimitSystem::IsGroupEnabled(std::string_view name) const {
	const Group* group = FindGroup(name);
	return group && group->enabled;
}

Vector3 MoveLimitSystem::Resolve(const Vector3& position, float radius) const {
	Vector3 p = position;

	// ================- KeepInside -================
	// 有効なボリュームのうち、どれか1つの中にいればOK(和集合)。
	// どれにも入っていなければ、一番近いボリュームの内側へ戻す
	bool hasInside = false;
	bool isInside = false;
	Vector3 best = p;
	float bestDistanceSq = FLT_MAX;
	for (const MoveLimitVolume& volume : volumes_) {
		if (volume.mode != MoveLimitVolume::Mode::KeepInside || !IsActive(volume)) {
			continue;
		}
		hasInside = true;
		const Vector3 q = volume.shape->ClampInside(p, radius);
		const float distanceSq = DistanceSq(q, p);
		if (distanceSq < kEpsilonSq) {
			isInside = true;
			break;
		}
		if (distanceSq < bestDistanceSq) {
			bestDistanceSq = distanceSq;
			best = q;
		}
	}
	if (hasInside && !isInside) {
		p = best;
	}

	// ================- KeepOutside -================
	// 押し出した先で別のボリュームにめり込むことがあるため数回繰り返す
	for (int i = 0; i < kPushIterations; ++i) {
		bool moved = false;
		for (const MoveLimitVolume& volume : volumes_) {
			if (volume.mode != MoveLimitVolume::Mode::KeepOutside || !IsActive(volume)) {
				continue;
			}
			const Vector3 q = volume.shape->PushOutside(p, radius);
			if (DistanceSq(q, p) > kEpsilonSq) {
				p = q;
				moved = true;
			}
		}
		if (!moved) {
			break;
		}
	}

	return p;
}

void MoveLimitSystem::UpdateRenderer() {
	lineRenderer_.Begin();
	if (showVolumes_) {
		for (int i = 0; i < static_cast<int>(volumes_.size()); ++i) {
			const MoveLimitVolume& volume = volumes_[i];
			if (!showOtherGroups_ && volume.group != groupSelector_.GetCurrent()) {
				continue;
			}
			const bool active = IsActive(volume);
			if (!active && !showDisabled_ && i != selected_) {
				continue;
			}
			Vector4 color = volume.mode == MoveLimitVolume::Mode::KeepInside ? kInsideColor : kOutsideColor;
			if (i == selected_) {
				color = kSelectedColor;
			}
			if (!active) {
				color = Scale(color, kDisabledScale);
			}

			lineRenderer_.AddShape(*volume.shape, color);
		}
	}
	lineRenderer_.End();
}

void MoveLimitSystem::Draw(DCC* dcc, const Camera* camera) {
	lineRenderer_.Draw(dcc, camera);
}

void MoveLimitSystem::DrawEditorImGui() {
#ifdef USE_IMGUI
	// ================- グループ -================
	std::vector<std::string> groupNames;
	for (const Group& group : groups_) {
		groupNames.push_back(group.name);
	}
	std::vector<std::string> usedGroups;
	for (const MoveLimitVolume& volume : volumes_) {
		usedGroups.push_back(volume.group);
	}
	ImGui::SetNextItemWidth(200.0f);
	if (groupSelector_.DrawImGui("Group", groupNames, usedGroups)) {
		selected_ = -1;
	}

	// ここでの切り替えはプレビュー用(保存しない)。初期状態はコードの RegisterGroup で決める
	if (Group* group = FindGroup(groupSelector_.GetCurrent())) {
		ImGui::Checkbox("Enabled", &group->enabled);
		ImGui::SetItemTooltip("Preview only (not saved). Default: %s", group->defaultEnabled ? "on" : "off");
		ImGui::SameLine();
	}
	if (ImGui::Button("Reset All Groups")) {
		for (Group& group : groups_) {
			group.enabled = group.defaultEnabled;
		}
	}
	ImGui::SetItemTooltip("Set Enabled of every group back to its default");

	// ================- 一覧 -================
	// 編集中のグループに属するものだけを出す。番号はグループ内で振る
	ImGui::SeparatorText("Volumes");
	if (ImGui::BeginListBox("##Volumes", ImVec2(-FLT_MIN, 8.0f * ImGui::GetTextLineHeightWithSpacing()))) {
		int number = 0;
		for (int i = 0; i < static_cast<int>(volumes_.size()); ++i) {
			const MoveLimitVolume& volume = volumes_[i];
			if (volume.group != groupSelector_.GetCurrent()) {
				continue;
			}
			const std::string label = std::to_string(number++) + ": " + volume.shape->GetTypeName()
				+ " / " + MoveLimitVolume::ToString(volume.mode) + "##" + std::to_string(i);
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
		MoveLimitVolume volume;
		volume.shape = AreaShapeFactory::Create(typeNames[addTypeIndex_]);
		volume.group = groupSelector_.GetCurrent();
		if (IsValidSelection()) {
			// モードは選択中のものを引き継ぐ
			volume.mode = volumes_[selected_].mode;
		}
		AddVolume(std::move(volume));
	}
	ImGui::SetItemTooltip("Add the chosen shape to the current group at the player position");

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
		MoveLimitVolume& volume = volumes_[selected_];
		ImGui::SeparatorText((std::string("Selected : ") + volume.shape->GetTypeName()).c_str());
		ImGui::PushID(selected_);

		// グループ
		groupSelector_.DrawMoveToImGui("Move To Group", groupNames, volume.group);

		// モード
		int modeIndex = static_cast<int>(volume.mode);
		const char* modeNames[] = {
			MoveLimitVolume::ToString(MoveLimitVolume::Mode::KeepInside),
			MoveLimitVolume::ToString(MoveLimitVolume::Mode::KeepOutside)
		};
		if (ImGui::Combo("Mode", &modeIndex, modeNames, IM_ARRAYSIZE(modeNames))) {
			volume.mode = static_cast<MoveLimitVolume::Mode>(modeIndex);
		}

		// 形状
		if (volume.shape->DrawImGui()) {
			volume.shape->Validate();
		}
		if (ImGui::Button("Move To Player") && player_) {
			volume.shape->SetPivot(player_->GetPosition());
		}

		// ギズモ
		gizmo_.DrawOptionImGui(*volume.shape);
		ImGui::PopID();
	}

	// ================- 表示 -================
	ImGui::SeparatorText("View");
	ImGui::Checkbox("Show Volumes", &showVolumes_);
	ImGui::SameLine();
	ImGui::Checkbox("Show Other Groups", &showOtherGroups_);
	ImGui::SameLine();
	ImGui::Checkbox("Show Disabled", &showDisabled_);
	ImGui::Text("Dots: %u / %u", lineRenderer_.GetDotCount(), AreaLineRenderer::kMaxInstanceCount);

	// ================- 保存 -================
	ImGui::SeparatorText("File");
	if (ImGui::Button("Save")) {
		Save();
	}
	ImGui::SameLine();
	if (ImGui::Button("Reload")) {
		std::vector<MoveLimitVolume> loaded;
		if (MoveLimitFile::Load(loaded)) {
			volumes_ = std::move(loaded);
			selected_ = -1;
		}
	}
#endif
}

void MoveLimitSystem::DrawGizmo(const Camera* camera) {
	if (IsValidSelection()) {
		gizmo_.Manipulate(*volumes_[selected_].shape, camera, "MoveLimitSystem");
	}
}

void MoveLimitSystem::Save() const {
	MoveLimitFile::Save(volumes_);
}

// ================================================================
// private
// ================================================================

const MoveLimitSystem::Group* MoveLimitSystem::FindGroup(std::string_view name) const {
	for (const Group& group : groups_) {
		if (group.name == name) {
			return &group;
		}
	}
	return nullptr;
}

MoveLimitSystem::Group* MoveLimitSystem::FindGroup(std::string_view name) {
	for (Group& group : groups_) {
		if (group.name == name) {
			return &group;
		}
	}
	return nullptr;
}

bool MoveLimitSystem::IsActive(const MoveLimitVolume& volume) const {
	// 未登録のグループに属するボリュームは判定しない
	const Group* group = FindGroup(volume.group);
	return group && group->enabled;
}

bool MoveLimitSystem::IsValidSelection() const {
	return selected_ >= 0 && selected_ < static_cast<int>(volumes_.size());
}

void MoveLimitSystem::AddVolume(MoveLimitVolume volume) {
	if (!volume.shape) {
		return;
	}
	volume.shape->Validate();
	if (player_) {
		volume.shape->SetPivot(player_->GetPosition());
	}
	volumes_.push_back(std::move(volume));
	selected_ = static_cast<int>(volumes_.size()) - 1;
}
