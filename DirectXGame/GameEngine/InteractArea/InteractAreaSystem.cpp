#include "InteractAreaSystem.h"
#include <Tool/Binary/BinaryManager.h>
#include <Tool/Binary/ConfigFile.h>
#include <Utility/MatrixFactory.h>
#include <algorithm>
#include <cfloat>
#include <cstdint>
#include <exception>
#include <utility>
#include <imgui/imgui.h>

namespace {
	// v2: エリアごとの Config を追加
	// v3: Config を全エリア共通にして先頭へ移動 (v1, v2 も読める。v2 は最初のエリアの設定を引き継ぐ)
	// v4: 色を状態ごとのプリセットにした (v3 以前の色は Active へ引き継ぐ)
	constexpr uint32_t kVersion = 4;
	const std::string kFileName = "InteractAreas.bin";
	constexpr uint32_t kMaxCount = 1024;

	constexpr float kMaxLinkScale = 100.0f;

	struct FileData {
		InteractAreaSystem::Config config;
		std::vector<InteractAreaSystem::Area> areas;
	};

	/// @brief ファイルを読み込む。欠損・破損なら out を変更せず false
	bool LoadFile(FileData& out) {
		BinaryManager file;
		uint32_t version = 0;
		if (!file.Boot(kFileName) || !ConfigFile::ReadVersion(file, 1, kVersion, version)) {
			return false;
		}

		FileData loaded;
		if (version >= 3 && !loaded.config.Load(file, version)) {
			return false;
		}

		uint32_t count = 0;
		file.Reverse(count);
		if (file.IsFailed() || count > kMaxCount) {
			return false;
		}
		loaded.areas.resize(count);
		for (uint32_t i = 0; i < count; ++i) {
			InteractAreaSystem::Area& area = loaded.areas[i];
			file.Reverse(area.name);
			if (!area.shape.Load(file)) {
				return false;
			}
			area.shape.Validate();

			if (version == 2) {
				InteractAreaSystem::Config config;
				if (!config.Load(file, version)) {
					return false;
				}
				if (i == 0) {
					loaded.config = config;
				}
			}
		}
		loaded.config.Validate();
		out = std::move(loaded);
		return true;
	}

	/// @brief 同じ名前の保存された配置があれば area に反映する
	void ApplySavedShape(const FileData& data, InteractAreaSystem::Area& area) {
		for (const InteractAreaSystem::Area& saved : data.areas) {
			if (saved.name == area.name) {
				area.shape = saved.shape;
				return;
			}
		}
	}
}

void InteractAreaSystem::ColorPreset::Save(BinaryManager& manager) const {
	manager.Register(outsideColor);
	manager.Register(insideColor);
	manager.Register(nearColor);
}

void InteractAreaSystem::ColorPreset::Load(BinaryManager& manager) {
	manager.Reverse(outsideColor);
	manager.Reverse(insideColor);
	manager.Reverse(nearColor);
}

void InteractAreaSystem::ColorPreset::Validate(const ColorPreset& defaults) {
	outsideColor = ConfigFile::SanitizeColor(outsideColor, defaults.outsideColor);
	insideColor = ConfigFile::SanitizeColor(insideColor, defaults.insideColor);
	nearColor = ConfigFile::SanitizeColor(nearColor, defaults.nearColor);
}

bool InteractAreaSystem::ColorPreset::DrawImGui([[maybe_unused]] const char* label) {
	bool changed = false;
#ifdef USE_IMGUI
	if (ImGui::TreeNodeEx(label, ImGuiTreeNodeFlags_DefaultOpen)) {
		changed |= ImGui::ColorEdit4("Outside Color", &outsideColor.x);
		ImGui::SetItemTooltip("While the player is outside");
		changed |= ImGui::ColorEdit4("Inside Color", &insideColor.x);
		ImGui::SetItemTooltip("While the player is inside");
		changed |= ImGui::ColorEdit4("Near Color", &nearColor.x);
		ImGui::SetItemTooltip("Particles close to the player");
		ImGui::TreePop();
	}
#endif
	return changed;
}

void InteractAreaSystem::Config::Save(BinaryManager& manager) const {
	manager.Register(linkScale);
	activeColors.Save(manager);
	waitInitializeColors.Save(manager);
}

bool InteractAreaSystem::Config::Load(BinaryManager& manager, uint32_t version) {
	manager.Reverse(linkScale);
	activeColors.Load(manager);
	if (version >= 4) {
		waitInitializeColors.Load(manager);
	}
	return !manager.IsFailed();
}

void InteractAreaSystem::Config::Validate() {
	const Config defaults{};
	// 1 未満だと、中にいるのに線がつながらない
	linkScale = ConfigFile::Sanitize(linkScale, 1.0f, kMaxLinkScale, defaults.linkScale);
	activeColors.Validate(defaults.activeColors);
	waitInitializeColors.Validate(defaults.waitInitializeColors);
}

bool InteractAreaSystem::Config::DrawImGui() {
	bool changed = false;
#ifdef USE_IMGUI
	changed |= ImGui::DragFloat("Link Scale (x Radius)", &linkScale, 0.01f, 1.0f, kMaxLinkScale, "%.2f");
	changed |= activeColors.DrawImGui("Active");
	changed |= waitInitializeColors.DrawImGui("Wait Initialize");
#endif
	return changed;
}

InteractAreaSystem::InteractAreaSystem() {
	FileData data;
	if (LoadFile(data)) {
		config_ = data.config;
	}
}

void InteractAreaSystem::Register(const std::string& name, const CylinderShape& defaultShape) {
	for (Area& area : areas_) {
		if (area.name == name) {
			area.state = State::Active;
			area.acceptInput = true;
			return;
		}
	}

	Area area;
	area.name = name;
	area.shape = defaultShape;
	FileData data;
	if (LoadFile(data)) {
		ApplySavedShape(data, area);
	}
	areas_.push_back(area);
}

void InteractAreaSystem::Update(const Vector3& targetPosition, bool pressed) {
	targetPosition_ = targetPosition;
	current_ = -1;
	inside_ = false;

	float nearest = FLT_MAX;
	for (int i = 0; i < static_cast<int>(areas_.size()); ++i) {
		const Area& area = areas_[i];
		const bool inside = area.shape.Contains(targetPosition);
		const float distance = (GetNearestPointOnAxis(area.shape, targetPosition) - targetPosition).Length();

		// 線がつながらない距離なら反応しない
		if (!inside && distance > GetLinkDistance(area)) {
			continue;
		}

		// 中にいるものを優先し、同じ条件なら中心が近いほうを選ぶ
		const bool better = inside != inside_ ? inside : distance < nearest;
		if (better) {
			current_ = i;
			inside_ = inside;
			nearest = distance;
		}
	}

	interacted_ = inside_ && pressed && areas_[current_].acceptInput;
}

void InteractAreaSystem::SetState(std::string_view name, State state) {
	for (Area& area : areas_) {
		if (area.name == name) {
			area.state = state;
		}
	}
}

void InteractAreaSystem::SetAcceptInput(std::string_view name, bool accept) {
	for (Area& area : areas_) {
		if (area.name == name) {
			area.acceptInput = accept;
		}
	}
}

InteractAreaSystem::State InteractAreaSystem::GetState(std::string_view name) const {
	for (const Area& area : areas_) {
		if (area.name == name) {
			return area.state;
		}
	}
	return State::Active;
}

bool InteractAreaSystem::IsInside(std::string_view name) const {
	return inside_ && IsCurrent(name);
}

bool InteractAreaSystem::IsInteracted(std::string_view name) const {
	return interacted_ && IsCurrent(name);
}

Matrix4x4 InteractAreaSystem::GetMatrix(std::string_view name) const {
	for (const Area& area : areas_) {
		if (area.name == name) {
			// 高さを変えても原点がずれないように、円柱の真ん中ではなく底を使う
			const Vector3 pivot = area.shape.GetPivot();
			return Matrix::MakeTranslationMatrix(Vector3(pivot.x, area.shape.GetBottomY(), pivot.z));
		}
	}
	return Matrix4x4::Identity();
}

Vector3 InteractAreaSystem::GetNearestPointOnAxis(const CylinderShape& shape, const Vector3& point) {
	const Vector3 center = shape.GetPivot();
	return { center.x, std::clamp(point.y, shape.GetBottomY(), shape.GetTopY()), center.z };
}

void InteractAreaSystem::DrawEditorImGui() {
#ifdef USE_IMGUI
	// ================- 全エリア共通 -================
	ImGui::SeparatorText("Common");
	if (config_.DrawImGui()) {
		config_.Validate();
	}

	// ================- 一覧 -================
	ImGui::SeparatorText("Areas");
	if (ImGui::BeginListBox("##Areas", ImVec2(-FLT_MIN, 6.0f * ImGui::GetTextLineHeightWithSpacing()))) {
		for (int i = 0; i < static_cast<int>(areas_.size()); ++i) {
			std::string label = areas_[i].name;
			if (i == current_) {
				label += inside_ ? " (inside)" : " (linked)";
			}
			label += "##" + std::to_string(i);
			if (ImGui::Selectable(label.c_str(), selected_ == i)) {
				selected_ = i;
			}
		}
		ImGui::EndListBox();
	}

	// ================- 選択中 -================
	if (IsValidSelection()) {
		Area& area = areas_[selected_];
		ImGui::SeparatorText(("Selected : " + area.name).c_str());
		ImGui::PushID(selected_);
		// 見た目の確認用。保存しない
		int state = static_cast<int>(area.state);
		if (ImGui::Combo("State (not saved)", &state, "Active\0Wait Initialize\0")) {
			area.state = static_cast<State>(state);
		}
		ImGui::Text("Accept Input: %s", area.acceptInput ? "true" : "false");
		if (area.shape.DrawImGui()) {
			area.shape.Validate();
		}
		ImGui::Text("Link Distance: %.2f", GetLinkDistance(area));
		if (ImGui::Button("Move To Player")) {
			area.shape.SetPivot(targetPosition_);
		}
		gizmo_.DrawOptionImGui(area.shape);
		ImGui::PopID();
	}

	// ================- 保存 -================
	ImGui::SeparatorText("File");
	if (ImGui::Button("Save")) {
		Save();
	}
	ImGui::SameLine();
	if (ImGui::Button("Reload")) {
		FileData data;
		if (LoadFile(data)) {
			config_ = data.config;
			for (Area& area : areas_) {
				ApplySavedShape(data, area);
			}
		}
	}
#endif
}

void InteractAreaSystem::DrawGizmo(const Camera* camera) {
	if (IsValidSelection()) {
		gizmo_.Manipulate(areas_[selected_].shape, camera, "InteractAreaSystem");
	}
}

void InteractAreaSystem::Save() const {
	BinaryManager file;
	file.Register(kVersion);
	config_.Save(file);
	file.Register(static_cast<uint32_t>(areas_.size()));
	for (const Area& area : areas_) {
		file.Register(area.name);
		area.shape.Save(file);
	}
	try {
		file.Write(kFileName);
	} catch (const std::exception&) {
		// 保存できなくてもゲームは続ける
	}
}

// ================================================================
// private
// ================================================================

bool InteractAreaSystem::IsCurrent(std::string_view name) const {
	return current_ >= 0 && areas_[current_].name == name;
}

bool InteractAreaSystem::IsValidSelection() const {
	return selected_ >= 0 && selected_ < static_cast<int>(areas_.size());
}
