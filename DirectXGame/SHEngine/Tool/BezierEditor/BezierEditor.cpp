#include "BezierEditor.h"
#include "BezierEditorLog.h"
#include "Data/BezierPathIO.h"
#include <Camera/Camera.h>
#include <Render/Screen/Display.h>

#include <algorithm>
#include <cfloat>
#include <cmath>
#include <cstdio>
#include <cstring>

#ifdef USE_IMGUI
#include <imgui/imgui.h>
#include <imgui/ImGuizmo.h>
#endif

namespace {
	constexpr float kStatusDuration = 3.0f;

#ifdef USE_IMGUI
	constexpr const char* kHandleModeNames[] = { "整列 (Aligned)", "対称 (Mirrored)", "自由 (Free)", "自動 (Auto)" };
	constexpr const char* kUpModeNames[] = { "ワールドの上に合わせる", "ねじれ最小 (RMF)" };
	static_assert(IM_ARRAYSIZE(kHandleModeNames) == static_cast<int>(BezierHandleMode::kCount));
	static_assert(IM_ARRAYSIZE(kUpModeNames) == static_cast<int>(BezierUpMode::kCount));

	// 見た目
	constexpr float kPickRadius = 10.0f;
	constexpr float kPointRadius = 6.0f;
	constexpr float kHandleSize = 4.0f;
	constexpr ImU32 kSelectedPathColor = IM_COL32(255, 200, 60, 255);
	constexpr ImU32 kOtherPathColor = IM_COL32(170, 170, 170, 150);
	constexpr ImU32 kRightColor = IM_COL32(235, 90, 90, 220);
	constexpr ImU32 kUpColor = IM_COL32(90, 220, 110, 220);
	constexpr ImU32 kPointColor = IM_COL32(255, 255, 255, 255);
	constexpr ImU32 kAutoPointColor = IM_COL32(110, 200, 255, 255);
	constexpr ImU32 kSelectedColor = IM_COL32(255, 240, 0, 255);
	constexpr ImU32 kHandleLineColor = IM_COL32(200, 200, 200, 180);
	constexpr ImU32 kHandleColor = IM_COL32(200, 140, 255, 255);
	constexpr ImU32 kOutlineColor = IM_COL32(0, 0, 0, 200);

	float DistanceSquared(const ImVec2& a, const ImVec2& b) {
		const float x = a.x - b.x;
		const float y = a.y - b.y;
		return x * x + y * y;
	}

	Matrix4x4 MakeTranslation(const Vector3& v) {
		Matrix4x4 m = Matrix4x4::Identity();
		m.m[3][0] = v.x;
		m.m[3][1] = v.y;
		m.m[3][2] = v.z;
		return m;
	}
#endif
}

//==============================================================
// 生成・破棄
//==============================================================

BezierEditor::BezierEditor() {
	LoadAll();
	if (!items_.empty()) {
		SelectItem(0);
	}
	BezierEditorLog::Get()->info("BezierEditor initialized: {} path(s) in {}", items_.size(), BezierPathIO::GetDirectory());
	Update();
}

BezierEditor::~BezierEditor() {
	// 未保存の変更 (一度も保存していない新規のパスも含む) は、終了時に自動で保存する
	for (Item& item : items_) {
		if (item.IsDirty() && SaveItem(item)) {
			BezierEditorLog::Get()->info("Auto saved on exit: {}", item.name);
		}
	}
}

//==============================================================
// ファイル
//==============================================================

void BezierEditor::LoadAll() {
	items_.clear();
	for (const std::string& name : BezierPathIO::ListItems()) {
		Item item;
		if (!BezierPathIO::Load(item.path, name)) {
			continue;
		}
		item.name = name;
		item.savedName = name;
		item.savedPath = item.path;
		item.committed = item.path;
		items_.push_back(std::move(item));
	}
}

bool BezierEditor::SaveItem(Item& item) {
	if (!BezierPathIO::Save(item.path, item.name)) {
		SetStatus("保存に失敗しました: " + item.name);
		return false;
	}
	// 名前を変えた場合は古いファイルを消す
	if (!item.savedName.empty() && item.savedName != item.name) {
		BezierPathIO::Remove(item.savedName);
	}
	item.savedName = item.name;
	item.savedPath = item.path;
	const std::string savedPath = BezierPathIO::GetDirectory() + item.name + BezierPathIO::kExtension;
	SetStatus("保存しました: " + savedPath);
	BezierEditorLog::Get()->info("Saved: {}", savedPath);
	return true;
}

bool BezierEditor::SaveSelected() {
	Item* item = GetSelectedItem();
	return item ? SaveItem(*item) : false;
}

void BezierEditor::SaveAll() {
	for (Item& item : items_) {
		if (item.IsDirty()) {
			SaveItem(item);
		}
	}
}

void BezierEditor::SetStatus(const std::string& message) {
	status_ = message;
	statusTimer_ = kStatusDuration;
}

//==============================================================
// アイテム
//==============================================================

BezierEditor::Item* BezierEditor::GetSelectedItem() {
	if (selectedItem_ < 0 || selectedItem_ >= static_cast<int>(items_.size())) {
		return nullptr;
	}
	return &items_[selectedItem_];
}

BezierEditor::Item* BezierEditor::FindItem(const std::string& name) {
	for (Item& item : items_) {
		if (item.name == name) {
			return &item;
		}
	}
	return nullptr;
}

const BezierEditor::Item* BezierEditor::FindItem(const std::string& name) const {
	for (const Item& item : items_) {
		if (item.name == name) {
			return &item;
		}
	}
	return nullptr;
}

void BezierEditor::SelectItem(int index) {
	selectedItem_ = (index >= 0 && index < static_cast<int>(items_.size())) ? index : -1;
	selectedPoint_ = -1;
	selectedPart_ = Part::kPoint;
	const Item* item = GetSelectedItem();
	std::snprintf(nameBuffer_, sizeof(nameBuffer_), "%s", item ? item->name.c_str() : "");
}

void BezierEditor::CreateItem() {
	Item item;
	item.name = MakeUniqueName("NewPath", nullptr);
	// 最初から形が見えるように、2点の直線で作る
	item.path.AppendPoint();
	item.path.AppendPoint();
	item.committed = item.path;
	items_.push_back(std::move(item));
	SelectItem(static_cast<int>(items_.size()) - 1);
}

void BezierEditor::DeleteSelectedItem() {
	Item* item = GetSelectedItem();
	if (!item) {
		return;
	}
	if (!item->savedName.empty()) {
		BezierPathIO::Remove(item->savedName);
	}
	SetStatus("削除しました: " + item->name);
	BezierEditorLog::Get()->info("Deleted: {}", item->name);
	items_.erase(items_.begin() + selectedItem_);
	SelectItem(std::min(selectedItem_, static_cast<int>(items_.size()) - 1));
}

std::string BezierEditor::MakeUniqueName(const std::string& baseName, const Item* ignore) const {
	const std::string base = BezierPathIO::SanitizeName(baseName);
	auto isUsed = [&](const std::string& name) {
		for (const Item& item : items_) {
			if (&item != ignore && item.name == name) {
				return true;
			}
		}
		return false;
	};
	if (!isUsed(base)) {
		return base;
	}
	for (int i = 1;; ++i) {
		const std::string candidate = base + "_" + std::to_string(i);
		if (!isUsed(candidate)) {
			return candidate;
		}
	}
}

const BezierPath* BezierEditor::GetPath(const std::string& name) const {
	const Item* item = FindItem(name);
	return item ? &item->path : nullptr;
}

const BezierFrameLUT* BezierEditor::GetLUT(const std::string& name) const {
	const Item* item = FindItem(name);
	return item ? &item->lut : nullptr;
}

uint32_t BezierEditor::GetRevision(const std::string& name) const {
	const Item* item = FindItem(name);
	return item ? item->revision : 0;
}

std::vector<std::string> BezierEditor::GetPathNames() const {
	std::vector<std::string> names;
	names.reserve(items_.size());
	for (const Item& item : items_) {
		names.push_back(item.name);
	}
	return names;
}

bool BezierEditor::SetParentMatrix(const std::string& name, const Matrix4x4& parent) {
	Item* item = FindItem(name);
	if (!item) {
		return false;
	}
	item->parentMatrix = parent;
	item->inverseParentMatrix = parent.Inverse();
	item->hasParent = true;
	return true;
}

void BezierEditor::ClearParentMatrix(const std::string& name) {
	if (Item* item = FindItem(name)) {
		item->parentMatrix = Matrix4x4::Identity();
		item->inverseParentMatrix = Matrix4x4::Identity();
		item->hasParent = false;
	}
}

//==============================================================
// 更新
//==============================================================

void BezierEditor::Update() {
#ifdef USE_IMGUI
	if (statusTimer_ > 0.0f) {
		statusTimer_ -= ImGui::GetIO().DeltaTime;
	}
	HandleShortcuts(GetSelectedItem(), viewportHovered_);
#endif

	// Auto ハンドルを合わせてから、変更のあったパスの LUT を作り直す
	for (Item& item : items_) {
		item.path.UpdateAutoHandles();
		if (!item.lutBuilt || item.lutSpacing != lutSpacing_ || !(item.path == item.lutSource)) {
			item.lut.Build(item.path, lutSpacing_);
			item.lutSource = item.path;
			item.lutSpacing = lutSpacing_;
			if (item.lutBuilt) {
				++item.revision;
			}
			item.lutBuilt = true;
		}
	}

#ifdef USE_IMGUI
	// 操作が一段落したら Undo 履歴に積む
	if (Item* item = GetSelectedItem()) {
		if (!ImGui::IsAnyItemActive() && !isGizmoUsing_) {
			CommitIfChanged(*item);
		}
	}
#endif
}

//==============================================================
// 編集
//==============================================================

void BezierEditor::CommitIfChanged(Item& item) {
	if (item.path == item.committed) {
		return;
	}
	item.undo.push_back(item.committed);
	if (item.undo.size() > kMaxUndo) {
		item.undo.pop_front();
	}
	item.redo.clear();
	item.committed = item.path;
}

void BezierEditor::Undo(Item& item) {
	CommitIfChanged(item);
	if (item.undo.empty()) {
		return;
	}
	item.redo.push_back(item.path);
	item.path = item.undo.back();
	item.undo.pop_back();
	item.committed = item.path;
	if (selectedPoint_ >= static_cast<int>(item.path.points.size())) {
		SelectPoint(-1);
	}
}

void BezierEditor::Redo(Item& item) {
	if (item.redo.empty()) {
		return;
	}
	item.undo.push_back(item.path);
	item.path = item.redo.back();
	item.redo.pop_back();
	item.committed = item.path;
	if (selectedPoint_ >= static_cast<int>(item.path.points.size())) {
		SelectPoint(-1);
	}
}

void BezierEditor::SelectPoint(int index, Part part) {
	selectedPoint_ = index;
	selectedPart_ = index >= 0 ? part : Part::kPoint;
}

void BezierEditor::DeleteSelectedPoint(Item& item) {
	if (selectedPoint_ < 0 || selectedPoint_ >= static_cast<int>(item.path.points.size())) {
		return;
	}
	item.path.points.erase(item.path.points.begin() + selectedPoint_);
	const int count = static_cast<int>(item.path.points.size());
	SelectPoint(count == 0 ? -1 : std::min(selectedPoint_, count - 1));
}

void BezierEditor::InsertPointAfterSelected(Item& item) {
	const uint32_t segmentCount = item.path.GetSegmentCount();
	if (selectedPoint_ >= 0 && static_cast<uint32_t>(selectedPoint_) < segmentCount) {
		// 次の点との間に、形を変えずに挿入する
		SelectPoint(static_cast<int>(item.path.InsertPoint(static_cast<uint32_t>(selectedPoint_), 0.5f)));
	} else {
		SelectPoint(static_cast<int>(item.path.AppendPoint()));
	}
}

void BezierEditor::HandleShortcuts([[maybe_unused]] Item* item, [[maybe_unused]] bool viewportHovered) {
#ifdef USE_IMGUI
	if (!windowFocused_ && !viewportHovered) {
		return;
	}
	if (ImGui::GetIO().WantTextInput) {
		return;
	}
	if (ImGui::IsKeyChordPressed(ImGuiMod_Ctrl | ImGuiKey_S)) {
		SaveSelected();
	}
	if (!item || isGizmoUsing_) {
		return;
	}
	if (ImGui::IsKeyChordPressed(ImGuiMod_Ctrl | ImGuiKey_Z)) {
		Undo(*item);
	} else if (ImGui::IsKeyChordPressed(ImGuiMod_Ctrl | ImGuiKey_Y) ||
		ImGui::IsKeyChordPressed(ImGuiMod_Ctrl | ImGuiMod_Shift | ImGuiKey_Z)) {
		Redo(*item);
	} else if (ImGui::IsKeyPressed(ImGuiKey_Delete, false)) {
		DeleteSelectedPoint(*item);
	}
#endif
}

//==============================================================
// UI
//==============================================================

void BezierEditor::DrawWindow() {
#ifdef USE_IMGUI
	if (ImGui::Begin("BezierEditor")) {
		DrawImGui();
	} else {
		windowFocused_ = false;
	}
	ImGui::End();
#endif
}

void BezierEditor::DrawImGui() {
#ifdef USE_IMGUI
	windowFocused_ = ImGui::IsWindowFocused(ImGuiFocusedFlags_RootAndChildWindows);

	DrawToolbar();
	ImGui::Separator();

	DrawItemList();
	ImGui::SameLine();

	ImGui::BeginChild("##BezierDetail", ImVec2(0.0f, 0.0f));
	if (Item* item = GetSelectedItem()) {
		DrawPathSettings(*item);
		DrawPointList(*item);
		DrawPointInspector(*item);
	} else {
		ImGui::TextDisabled("パスを選択するか、「新規」で作成してください");
	}
	DrawViewOptions();
	ImGui::EndChild();

	// 削除の確認
	if (deletePopupRequested_) {
		ImGui::OpenPopup("パスの削除");
		deletePopupRequested_ = false;
	}
	if (ImGui::BeginPopupModal("パスの削除", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
		const Item* item = GetSelectedItem();
		ImGui::Text("「%s」を削除しますか？", item ? item->name.c_str() : "");
		ImGui::TextDisabled("保存済みのファイルも削除され、元に戻せません");
		if (ImGui::Button("削除する")) {
			DeleteSelectedItem();
			ImGui::CloseCurrentPopup();
		}
		ImGui::SameLine();
		if (ImGui::Button("キャンセル")) {
			ImGui::CloseCurrentPopup();
		}
		ImGui::EndPopup();
	}
#endif
}

void BezierEditor::DrawToolbar() {
#ifdef USE_IMGUI
	Item* item = GetSelectedItem();

	ImGui::BeginDisabled(!item);
	if (ImGui::Button("保存")) {
		SaveSelected();
	}
	ImGui::EndDisabled();
	ImGui::SameLine();
	if (ImGui::Button("すべて保存")) {
		SaveAll();
	}
	ImGui::SameLine();
	ImGui::BeginDisabled(!item || (item->undo.empty() && item->path == item->committed));
	if (ImGui::Button("Undo")) {
		Undo(*item);
	}
	ImGui::EndDisabled();
	ImGui::SameLine();
	ImGui::BeginDisabled(!item || item->redo.empty());
	if (ImGui::Button("Redo")) {
		Redo(*item);
	}
	ImGui::EndDisabled();

	if (statusTimer_ > 0.0f && !status_.empty()) {
		ImGui::SameLine();
		ImGui::TextDisabled("%s", status_.c_str());
	}
#endif
}

void BezierEditor::DrawItemList() {
#ifdef USE_IMGUI
	ImGui::BeginChild("##BezierItems", ImVec2(180.0f, 0.0f), ImGuiChildFlags_Borders | ImGuiChildFlags_ResizeX);

	if (ImGui::Button("新規")) {
		CreateItem();
	}
	ImGui::SameLine();
	ImGui::BeginDisabled(!GetSelectedItem());
	if (ImGui::Button("削除")) {
		deletePopupRequested_ = true;
	}
	ImGui::EndDisabled();
	ImGui::Separator();

	for (int i = 0; i < static_cast<int>(items_.size()); ++i) {
		const Item& item = items_[i];
		const std::string label = (item.IsDirty() ? item.name + " *" : item.name) + "##item" + std::to_string(i);
		if (ImGui::Selectable(label.c_str(), i == selectedItem_)) {
			SelectItem(i);
		}
	}

	ImGui::EndChild();
#endif
}

void BezierEditor::DrawPathSettings([[maybe_unused]] Item& item) {
#ifdef USE_IMGUI
	ImGui::SeparatorText("パス");

	ImGui::SetNextItemWidth(-FLT_MIN);
	ImGui::InputText("##Name", nameBuffer_, sizeof(nameBuffer_));
	if (ImGui::IsItemDeactivatedAfterEdit()) {
		item.name = MakeUniqueName(nameBuffer_, &item);
		std::snprintf(nameBuffer_, sizeof(nameBuffer_), "%s", item.name.c_str());
	}

	ImGui::Checkbox("閉じる (最後と最初をつなぐ)", &item.path.closed);

	int upMode = static_cast<int>(item.path.upMode);
	if (ImGui::Combo("上の決め方", &upMode, kUpModeNames, IM_ARRAYSIZE(kUpModeNames))) {
		item.path.upMode = static_cast<BezierUpMode>(upMode);
	}

	if (item.hasParent) {
		ImGui::TextDisabled("親行列あり (ビューポートはワールド座標で表示)");
	}
	ImGui::Text("制御点 %zu / 区間 %u", item.path.points.size(), item.path.GetSegmentCount());
	ImGui::Text("全長 %.2f m / フレーム %zu (間隔 %.3f m)",
		item.lut.GetLength(), item.lut.GetFrames().size(), item.lut.GetSpacing());
#endif
}

void BezierEditor::DrawPointList([[maybe_unused]] Item& item) {
#ifdef USE_IMGUI
	ImGui::SeparatorText("制御点");

	if (ImGui::Button("末尾に追加")) {
		SelectPoint(static_cast<int>(item.path.AppendPoint()));
	}
	ImGui::SameLine();
	if (ImGui::Button("選択の後に挿入")) {
		InsertPointAfterSelected(item);
	}
	ImGui::SameLine();
	ImGui::BeginDisabled(selectedPoint_ < 0);
	if (ImGui::Button("削除##Point")) {
		DeleteSelectedPoint(item);
	}
	ImGui::EndDisabled();

	ImGui::BeginChild("##BezierPoints", ImVec2(0.0f, 140.0f), ImGuiChildFlags_Borders | ImGuiChildFlags_ResizeY);
	for (int i = 0; i < static_cast<int>(item.path.points.size()); ++i) {
		const BezierControlPoint& point = item.path.points[i];
		char label[128];
		std::snprintf(label, sizeof(label), "#%d  (%.2f, %.2f, %.2f)%s##point%d", i,
			point.position.x, point.position.y, point.position.z,
			point.handleMode == BezierHandleMode::kAuto ? "  自動" : "", i);
		if (ImGui::Selectable(label, i == selectedPoint_)) {
			SelectPoint(i);
		}
	}
	ImGui::EndChild();
#endif
}

void BezierEditor::DrawPointInspector([[maybe_unused]] Item& item) {
#ifdef USE_IMGUI
	if (selectedPoint_ < 0 || selectedPoint_ >= static_cast<int>(item.path.points.size())) {
		return;
	}
	const uint32_t index = static_cast<uint32_t>(selectedPoint_);
	BezierControlPoint& point = item.path.points[index];

	ImGui::SeparatorText(("制御点 #" + std::to_string(index)).c_str());

	ImGui::DragFloat3("位置", &point.position.x, 0.05f);

	int mode = static_cast<int>(point.handleMode);
	if (ImGui::Combo("ハンドル", &mode, kHandleModeNames, IM_ARRAYSIZE(kHandleModeNames))) {
		point.handleMode = static_cast<BezierHandleMode>(mode);
		// 切り替えた時点で条件を満たすように、出のハンドルに合わせる
		if (point.handleMode == BezierHandleMode::kAligned || point.handleMode == BezierHandleMode::kMirrored) {
			item.path.ApplyHandleConstraint(index, true);
		}
	}

	ImGui::BeginDisabled(point.handleMode == BezierHandleMode::kAuto);
	if (ImGui::DragFloat3("入りハンドル", &point.inHandle.x, 0.05f)) {
		item.path.ApplyHandleConstraint(index, false);
	}
	if (ImGui::DragFloat3("出ハンドル", &point.outHandle.x, 0.05f)) {
		item.path.ApplyHandleConstraint(index, true);
	}
	ImGui::EndDisabled();

	ImGui::DragFloat("傾き (度)", &point.roll, 0.5f, -180.0f, 180.0f, "%.1f");
	ImGui::SetItemTooltip("前方向を軸にした傾き。正の値で右側が上がる");

	const char* partNames[] = { "制御点", "入りハンドル", "出ハンドル" };
	ImGui::TextDisabled("ギズモで編集中: %s", partNames[static_cast<int>(selectedPart_)]);
#endif
}

void BezierEditor::DrawViewOptions() {
#ifdef USE_IMGUI
	if (!ImGui::CollapsingHeader("表示設定")) {
		return;
	}
	ImGui::DragFloat("LUT の間隔 (m)", &lutSpacing_, 0.005f, 0.01f, 1.0f, "%.3f");
	ImGui::SetItemTooltip("弧長テーブルのフレーム間隔。小さいほど正確で重い");
	ImGui::Checkbox("フレームを表示", &showFrames_);
	ImGui::BeginDisabled(!showFrames_);
	ImGui::DragFloat("フレームの間隔 (m)", &frameInterval_, 0.05f, 0.1f, 100.0f, "%.2f");
	ImGui::DragFloat("フレームの幅 (m)", &frameWidth_, 0.01f, 0.01f, 10.0f, "%.2f");
	ImGui::EndDisabled();
	ImGui::Checkbox("すべてのハンドルを表示", &showAllHandles_);
	ImGui::Checkbox("ほかのパスも表示", &showOtherPaths_);
	lutSpacing_ = std::clamp(lutSpacing_, 0.01f, 1.0f);
	frameInterval_ = std::max(frameInterval_, 0.1f);
#endif
}

//==============================================================
// ビューポート
//==============================================================

void BezierEditor::DrawViewport([[maybe_unused]] const Camera* camera, [[maybe_unused]] SHEngine::Screen::Display* display) {
#ifdef USE_IMGUI
	viewportHovered_ = false;
	isGizmoHovered_ = false;
	if (!projector_.Begin(camera, display)) {
		return;
	}
	camera_ = camera;
	ImDrawList* drawList = projector_.GetDrawList();
	viewportHovered_ = projector_.IsMouseInside() && display->IsHovering();

	projector_.PushClip();
	if (showOtherPaths_) {
		for (int i = 0; i < static_cast<int>(items_.size()); ++i) {
			if (i != selectedItem_) {
				DrawPathOverlay(drawList, items_[i], false);
			}
		}
	}
	Item* item = GetSelectedItem();
	if (item) {
		DrawPathOverlay(drawList, *item, true);
		DrawControlPoints(drawList, *item);
	}
	projector_.PopClip();

	if (item) {
		ManipulateGizmo(*item);
	}
	if (viewportHovered_) {
		PickInViewport(item);
	}

	camera_ = nullptr;
#endif
}

void BezierEditor::DrawPathOverlay([[maybe_unused]] ImDrawList* drawList, [[maybe_unused]] const Item& item, [[maybe_unused]] bool selected) const {
#ifdef USE_IMGUI
	const auto& frames = item.lut.GetFrames();
	if (frames.size() < 2) {
		return;
	}

	// 曲線本体
	const ImU32 color = selected ? kSelectedPathColor : kOtherPathColor;
	const float thickness = selected ? 2.5f : 1.5f;
	ImVec2 prev;
	bool prevVisible = Project(item.ToWorld(frames[0].position), prev);
	for (size_t i = 1; i < frames.size(); ++i) {
		ImVec2 current;
		const bool visible = Project(item.ToWorld(frames[i].position), current);
		if (visible && prevVisible) {
			drawList->AddLine(prev, current, color, thickness);
		}
		prev = current;
		prevVisible = visible;
	}

	// フレーム(右: 赤 / 上: 緑)。枕木のように並べて、断面の向きを確認できるようにする
	if (!selected || !showFrames_) {
		return;
	}
	const float length = item.lut.GetLength();
	const float halfWidth = frameWidth_ * 0.5f;
	const uint32_t count = static_cast<uint32_t>(length / frameInterval_) + 1;
	for (uint32_t i = 0; i < count && i < 10000; ++i) {
		const BezierFrame frame = item.lut.Sample(static_cast<float>(i) * frameInterval_);
		ImVec2 left, right, center, top;
		if (Project(item.ToWorld(frame.position - frame.right * halfWidth), left) &&
			Project(item.ToWorld(frame.position + frame.right * halfWidth), right)) {
			drawList->AddLine(left, right, kRightColor, 1.5f);
		}
		if (Project(item.ToWorld(frame.position), center) && Project(item.ToWorld(frame.position + frame.up * halfWidth), top)) {
			drawList->AddLine(center, top, kUpColor, 1.5f);
		}
	}
#endif
}

void BezierEditor::DrawControlPoints([[maybe_unused]] ImDrawList* drawList, [[maybe_unused]] const Item& item) const {
#ifdef USE_IMGUI
	const auto& points = item.path.points;
	for (int i = 0; i < static_cast<int>(points.size()); ++i) {
		const BezierControlPoint& point = points[i];
		ImVec2 center;
		if (!Project(item.ToWorld(point.position), center)) {
			continue;
		}

		// ハンドル
		const bool pointSelected = i == selectedPoint_;
		if ((pointSelected || showAllHandles_) && point.handleMode != BezierHandleMode::kAuto) {
			const Vector3 handles[2] = { item.ToWorld(point.position + point.inHandle), item.ToWorld(point.position + point.outHandle) };
			const Part parts[2] = { Part::kInHandle, Part::kOutHandle };
			for (int h = 0; h < 2; ++h) {
				ImVec2 handle;
				if (!Project(handles[h], handle)) {
					continue;
				}
				const bool handleSelected = pointSelected && selectedPart_ == parts[h];
				drawList->AddLine(center, handle, kHandleLineColor, 1.0f);
				const ImVec2 half(kHandleSize, kHandleSize);
				drawList->AddRectFilled(ImVec2(handle.x - half.x, handle.y - half.y), ImVec2(handle.x + half.x, handle.y + half.y),
					handleSelected ? kSelectedColor : kHandleColor);
				drawList->AddRect(ImVec2(handle.x - half.x, handle.y - half.y), ImVec2(handle.x + half.x, handle.y + half.y), kOutlineColor);
			}
		}

		// 制御点
		const ImU32 fill = (pointSelected && selectedPart_ == Part::kPoint) ? kSelectedColor
			: (point.handleMode == BezierHandleMode::kAuto ? kAutoPointColor : kPointColor);
		drawList->AddCircleFilled(center, kPointRadius, fill);
		drawList->AddCircle(center, kPointRadius, pointSelected ? kSelectedColor : kOutlineColor, 0, pointSelected ? 2.0f : 1.0f);

		char label[16];
		std::snprintf(label, sizeof(label), "%d", i);
		drawList->AddText(ImVec2(center.x + kPointRadius + 2.0f, center.y - kPointRadius - 10.0f), kPointColor, label);
	}
#endif
}

void BezierEditor::PickInViewport([[maybe_unused]] Item* item) {
#ifdef USE_IMGUI
	if (!ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
		return;
	}
	// ギズモの矢印をクリックした場合は選択を変えない
	// (ImGuizmo::IsOver/IsUsing は PushID した ID でしか判定できないので、ManipulateGizmo で取得した値を使う)
	if (isGizmoHovered_ || isGizmoUsing_) {
		return;
	}
	if (!item) {
		return;
	}

	const ImVec2 mouse = ImGui::GetMousePos();
	float bestDistance = kPickRadius * kPickRadius;
	int bestIndex = -1;
	Part bestPart = Part::kPoint;

	const auto& points = item->path.points;
	for (int i = 0; i < static_cast<int>(points.size()); ++i) {
		const BezierControlPoint& point = points[i];
		ImVec2 screen;
		if (Project(item->ToWorld(point.position), screen)) {
			const float distance = DistanceSquared(screen, mouse);
			if (distance < bestDistance) {
				bestDistance = distance;
				bestIndex = i;
				bestPart = Part::kPoint;
			}
		}
		// ハンドルは表示しているものだけ選べる
		if ((i == selectedPoint_ || showAllHandles_) && point.handleMode != BezierHandleMode::kAuto) {
			const Vector3 handles[2] = { item->ToWorld(point.position + point.inHandle), item->ToWorld(point.position + point.outHandle) };
			const Part parts[2] = { Part::kInHandle, Part::kOutHandle };
			for (int h = 0; h < 2; ++h) {
				if (!Project(handles[h], screen)) {
					continue;
				}
				const float distance = DistanceSquared(screen, mouse);
				if (distance < bestDistance) {
					bestDistance = distance;
					bestIndex = i;
					bestPart = parts[h];
				}
			}
		}
	}

	if (bestIndex >= 0) {
		SelectPoint(bestIndex, bestPart);
		return;
	}

	if (ImGui::GetIO().KeyCtrl) {
		// 末尾に追加する。高さは選択中の点(なければ最後の点)のワールドでの高さに合わせる
		float height = item->ToWorld(Vector3{ 0.0f, 0.0f, 0.0f }).y;
		if (selectedPoint_ >= 0 && selectedPoint_ < static_cast<int>(points.size())) {
			height = item->ToWorld(points[selectedPoint_].position).y;
		} else if (!points.empty()) {
			height = item->ToWorld(points.back().position).y;
		}
		Vector3 position;
		if (Unproject(mouse, height, position)) {
			SelectPoint(static_cast<int>(item->path.AppendPointAt(item->ToLocal(position))));
		}
		return;
	}

	SelectPoint(-1);
#endif
}

void BezierEditor::ManipulateGizmo([[maybe_unused]] Item& item) {
#ifdef USE_IMGUI
	isGizmoUsing_ = false;
	isGizmoHovered_ = false;
	if (selectedPoint_ < 0 || selectedPoint_ >= static_cast<int>(item.path.points.size())) {
		return;
	}
	const uint32_t index = static_cast<uint32_t>(selectedPoint_);
	BezierControlPoint& point = item.path.points[index];
	if (point.handleMode == BezierHandleMode::kAuto && selectedPart_ != Part::kPoint) {
		selectedPart_ = Part::kPoint;
	}

	Vector3 target = point.position;
	if (selectedPart_ == Part::kInHandle) {
		target = point.position + point.inHandle;
	} else if (selectedPart_ == Part::kOutHandle) {
		target = point.position + point.outHandle;
	}

	float view[16];
	float projection[16];
	float world[16];
	const Matrix4x4 viewMatrix = camera_->GetViewMatrix();
	const Matrix4x4 projectionMatrix = camera_->GetProjectionMatrix();
	// ギズモはワールド座標に置き、動かした結果をローカル座標に戻す
	const Matrix4x4 worldMatrix = MakeTranslation(item.ToWorld(target));
	std::memcpy(view, viewMatrix.m, sizeof(view));
	std::memcpy(projection, projectionMatrix.m, sizeof(projection));
	std::memcpy(world, worldMatrix.m, sizeof(world));

	ImGuizmo::PushID("BezierEditor");
	ImGuizmo::Enable(true);
	const bool changed = ImGuizmo::Manipulate(view, projection, ImGuizmo::TRANSLATE, ImGuizmo::WORLD, world);
	// IsUsing/IsOver は「現在の ID == 編集中の ID」で判定するため、PopID より前に取得する
	isGizmoUsing_ = ImGuizmo::IsUsing();
	isGizmoHovered_ = ImGuizmo::IsOver();
	ImGuizmo::PopID();

	if (!changed) {
		return;
	}
	const Vector3 moved = item.ToLocal(Vector3{ world[12], world[13], world[14] });
	switch (selectedPart_) {
	case Part::kPoint:
		point.position = moved;
		break;
	case Part::kInHandle:
		point.inHandle = moved - point.position;
		item.path.ApplyHandleConstraint(index, false);
		break;
	case Part::kOutHandle:
		point.outHandle = moved - point.position;
		item.path.ApplyHandleConstraint(index, true);
		break;
	}
#endif
}

bool BezierEditor::Project(const Vector3& world, ImVec2& out) const {
	return projector_.Project(world, out);
}

bool BezierEditor::Unproject(const ImVec2& screen, float height, Vector3& out) const {
	return projector_.Unproject(screen, height, out);
}
