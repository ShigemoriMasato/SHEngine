#include "MoveLimitSystem.h"
#include <Camera/Camera.h>
#include <Space/SpaceGame/Common/GameMath.h>
#include <Space/SpaceGame/Player/SpacePlayer.h>
#include <Utility/MatrixFactory.h>
#include <algorithm>
#include <cfloat>
#include <cmath>
#include <cstring>
#include <imgui/imgui.h>
#include <imgui/ImGuizmo.h>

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
	renderer_.Initialize(dotModel, kMaxInstanceCount);
	modelRadius_ = renderer_.GetModelRadius();
	instances_.reserve(kMaxInstanceCount);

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
	instances_.clear();
	if (showVolumes_) {
		for (int i = 0; i < static_cast<int>(volumes_.size()); ++i) {
			const MoveLimitVolume& volume = volumes_[i];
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

			lineBuffer_.clear();
			volume.shape->CollectLines(lineBuffer_);
			for (const MoveLimitLine& line : lineBuffer_) {
				AddLineDots(line, color);
			}
		}
	}
	renderer_.SetInstances(instances_);
}

void MoveLimitSystem::Draw(DCC* dcc, const Camera* camera) {
	if (instances_.empty()) {
		return;
	}
	renderer_.Draw(dcc, camera);
}

void MoveLimitSystem::DrawEditorImGui() {
#ifdef USE_IMGUI
	// ================- グループ -================
	// ここでの切り替えはプレビュー用(保存しない)。初期状態はコードの RegisterGroup で決める
	ImGui::SeparatorText("Groups (preview, not saved)");
	for (Group& group : groups_) {
		ImGui::Checkbox(group.name.c_str(), &group.enabled);
		ImGui::SameLine();
		ImGui::TextDisabled("(default: %s)", group.defaultEnabled ? "on" : "off");
	}
	if (ImGui::Button("Reset Groups")) {
		for (Group& group : groups_) {
			group.enabled = group.defaultEnabled;
		}
	}

	// ================- 一覧 -================
	ImGui::SeparatorText("Volumes");
	if (ImGui::BeginListBox("##Volumes", ImVec2(-FLT_MIN, 8.0f * ImGui::GetTextLineHeightWithSpacing()))) {
		for (int i = 0; i < static_cast<int>(volumes_.size()); ++i) {
			const MoveLimitVolume& volume = volumes_[i];
			const bool known = FindGroup(volume.group) != nullptr;
			const std::string label = std::to_string(i) + ": [" + volume.group + (known ? "" : " ?") + "] "
				+ volume.shape->GetTypeName() + " / " + MoveLimitVolume::ToString(volume.mode)
				+ "##" + std::to_string(i);
			const bool active = IsActive(volume);
			if (!active) {
				ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled));
			}
			if (ImGui::Selectable(label.c_str(), selected_ == i)) {
				selected_ = i;
			}
			if (!active) {
				ImGui::PopStyleColor();
			}
		}
		ImGui::EndListBox();
	}

	// ================- 追加 -================
	// 形状は追加するときに選び、あとから変えない
	const std::vector<const char*>& typeNames = MoveLimitShapeFactory::GetTypeNames();
	addTypeIndex_ = std::clamp(addTypeIndex_, 0, static_cast<int>(typeNames.size()) - 1);
	ImGui::SetNextItemWidth(120.0f);
	ImGui::Combo("##AddType", &addTypeIndex_, typeNames.data(), static_cast<int>(typeNames.size()));
	ImGui::SameLine();
	if (ImGui::Button("Add")) {
		MoveLimitVolume volume;
		volume.shape = MoveLimitShapeFactory::Create(typeNames[addTypeIndex_]);
		if (IsValidSelection()) {
			// グループとモードは選択中のものを引き継ぐ
			volume.group = volumes_[selected_].group;
			volume.mode = volumes_[selected_].mode;
		} else if (!groups_.empty()) {
			volume.group = groups_.front().name;
		}
		AddVolume(std::move(volume));
	}
	ImGui::SetItemTooltip("Add the chosen shape at the player position");

	if (IsValidSelection()) {
		ImGui::SameLine();
		if (ImGui::Button("Duplicate")) {
			AddVolume(volumes_[selected_]);
		}
		ImGui::SetItemTooltip("Copy the selected volume to the player position");
		ImGui::SameLine();
		if (ImGui::Button("Delete")) {
			volumes_.erase(volumes_.begin() + selected_);
			selected_ = std::min(selected_, static_cast<int>(volumes_.size()) - 1);
		}
	}

	// ================- 選択中 -================
	if (IsValidSelection()) {
		MoveLimitVolume& volume = volumes_[selected_];
		ImGui::SeparatorText(("Volume " + std::to_string(selected_) + " : " + volume.shape->GetTypeName()).c_str());
		ImGui::PushID(selected_);

		// グループ
		const bool known = FindGroup(volume.group) != nullptr;
		const std::string preview = known ? volume.group : volume.group + " (unregistered)";
		if (ImGui::BeginCombo("Group", preview.c_str())) {
			for (const Group& group : groups_) {
				if (ImGui::Selectable(group.name.c_str(), group.name == volume.group)) {
					volume.group = group.name;
				}
			}
			ImGui::EndCombo();
		}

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
		ImGui::Checkbox("Show Gizmo", &showGizmo_);
		if (volume.shape->CanRotateY()) {
			ImGui::SameLine();
			if (ImGui::RadioButton("Translate", gizmoOperation_ == GizmoOperation::Translate)) {
				gizmoOperation_ = GizmoOperation::Translate;
			}
			ImGui::SameLine();
			if (ImGui::RadioButton("Rotate Y", gizmoOperation_ == GizmoOperation::RotateY)) {
				gizmoOperation_ = GizmoOperation::RotateY;
			}
		}
		ImGui::PopID();
	}

	// ================- 表示 -================
	ImGui::SeparatorText("View");
	ImGui::Checkbox("Show Volumes", &showVolumes_);
	ImGui::SameLine();
	ImGui::Checkbox("Show Disabled", &showDisabled_);
	ImGui::Text("Dots: %u / %u", static_cast<uint32_t>(instances_.size()), kMaxInstanceCount);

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

void MoveLimitSystem::DrawGizmo([[maybe_unused]] const Camera* camera) {
#ifdef USE_IMGUI
	if (!showGizmo_ || !camera || !IsValidSelection()) {
		return;
	}
	MoveLimitShape& shape = *volumes_[selected_].shape;
	const bool rotate = gizmoOperation_ == GizmoOperation::RotateY && shape.CanRotateY();

	float view[16];
	float projection[16];
	float world[16];
	const Matrix4x4 viewMatrix = camera->GetViewMatrix();
	const Matrix4x4 projectionMatrix = camera->GetProjectionMatrix();
	const Matrix4x4 worldMatrix = Matrix::MakeRotationYMatrix(shape.GetYaw()) * Matrix::MakeTranslationMatrix(shape.GetPivot());
	std::memcpy(view, viewMatrix.m, sizeof(view));
	std::memcpy(projection, projectionMatrix.m, sizeof(projection));
	std::memcpy(world, worldMatrix.m, sizeof(world));

	// 移動はYだけ形状のスナップ量で丸める(ドラッグ開始位置からの移動量がスナップ量の倍数になる)
	const float translateSnap[3] = { 0.0f, shape.GetSnapY(), 0.0f };

	ImGuizmo::PushID("MoveLimitSystem");
	ImGuizmo::Enable(true);
	const bool changed = rotate
		? ImGuizmo::Manipulate(view, projection, ImGuizmo::ROTATE_Y, ImGuizmo::WORLD, world)
		: ImGuizmo::Manipulate(view, projection, ImGuizmo::TRANSLATE, ImGuizmo::WORLD, world, nullptr, translateSnap);
	ImGuizmo::PopID();

	if (!changed) {
		return;
	}
	if (rotate) {
		// MakeRotationYMatrix の1行目は (cos, 0, -sin)
		shape.SetYaw(std::atan2(-world[2], world[0]));
	} else {
		shape.SetPivot({ world[12], world[13], world[14] });
	}
#endif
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

void MoveLimitSystem::AddLineDots(const MoveLimitLine& line, const Vector4& color) {
	const Vector3 diff = line.to - line.from;
	const float length = std::sqrt(GameMath::Dot(diff, diff));
	if (!std::isfinite(length) || length <= 0.0f) {
		AddDot(line.from, color);
		return;
	}
	// 終点は次の線分の始点と重なるので打たない
	const int count = std::clamp(static_cast<int>(length / kDotSpacing), 1, kMaxDotsPerLine);
	for (int i = 0; i < count; ++i) {
		const float t = static_cast<float>(i) / static_cast<float>(count);
		AddDot(line.from + diff * t, color);
	}
}

void MoveLimitSystem::AddDot(const Vector3& position, const Vector4& color) {
	if (instances_.size() >= kMaxInstanceCount) {
		return;
	}
	ModelInstance instance;
	instance.world = GameMath::MakeWorldMatrix(kDotRadius / modelRadius_, Matrix4x4::Identity(), position);
	instance.color = color;
	instance.param = { 0.0f, 0.0f, 0.0f, 0.0f };
	instances_.push_back(instance);
}
