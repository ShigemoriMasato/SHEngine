#include "PathProfileEditor.h"
#include "PathProfileEditorLog.h"
#include "Data/PathProfileIO.h"
#include <Assets/Model/ModelManager.h>
#include <Tool/BezierEditor/BezierEditor.h>
#include <Tool/BezierEditor/Data/BezierPathIO.h>

#include <algorithm>
#include <cfloat>
#include <cstdio>

#ifdef USE_IMGUI
#include <imgui/imgui.h>
#endif

namespace {
	constexpr float kStatusDuration = 3.0f;
	/// @brief ヒエラルキー内で部品を並べ替えるときのドラッグのペイロード名(中身は部品の番号 int)
	constexpr const char* kPartDragPayload = "SH_PATH_PART_INDEX";
}

//==============================================================
// 生成・破棄
//==============================================================

PathProfileEditor::PathProfileEditor(SHEngine::TextureManager* textureManager, SHEngine::ModelManager* modelManager, const BezierEditor* bezierEditor)
	: textureManager_(textureManager), modelManager_(modelManager), bezierEditor_(bezierEditor), modelBounds_(modelManager) {
	modelNames_ = SHEngine::ModelManager::SearchModelNames();
	LoadAll();
	if (!items_.empty()) {
		SelectItem(0);
	}
	PathProfileEditorLog::Get()->info("PathProfileEditor initialized: {} profile(s) in {}", items_.size(), PathProfileIO::GetDirectory());
}

PathProfileEditor::~PathProfileEditor() {
	// 未保存の変更 (一度も保存していない新規の部品構成も含む) は、終了時に自動で保存する
	for (Item& item : items_) {
		if (item.IsDirty() && SaveItem(item)) {
			PathProfileEditorLog::Get()->info("Auto saved on exit: {}", item.name);
		}
	}
}

//==============================================================
// ファイル
//==============================================================

void PathProfileEditor::LoadAll() {
	items_.clear();
	for (const std::string& name : PathProfileIO::ListItems()) {
		Item item;
		if (!PathProfileIO::Load(item.profile, name)) {
			continue;
		}
		item.name = name;
		item.savedName = name;
		item.savedProfile = item.profile;
		item.committed = item.profile;
		item.revisionSource = item.profile;
		items_.push_back(std::move(item));
	}
}

bool PathProfileEditor::SaveItem(Item& item) {
	if (!PathProfileIO::Save(item.profile, item.name)) {
		SetStatus("保存に失敗しました: " + item.name);
		return false;
	}
	// 名前を変えた場合は古いファイルを消す
	if (!item.savedName.empty() && item.savedName != item.name) {
		PathProfileIO::Remove(item.savedName);
	}
	item.savedName = item.name;
	item.savedProfile = item.profile;
	const std::string savedPath = PathProfileIO::GetDirectory() + item.name + PathProfileIO::kExtension;
	SetStatus("保存しました: " + savedPath);
	PathProfileEditorLog::Get()->info("Saved: {}", savedPath);
	return true;
}

bool PathProfileEditor::SaveSelected() {
	Item* item = GetSelectedItem();
	return item ? SaveItem(*item) : false;
}

void PathProfileEditor::SaveAll() {
	for (Item& item : items_) {
		if (item.IsDirty()) {
			SaveItem(item);
		}
	}
}

void PathProfileEditor::SetStatus(const std::string& message) {
	status_ = message;
	statusTimer_ = kStatusDuration;
}

//==============================================================
// アイテム
//==============================================================

PathProfileEditor::Item* PathProfileEditor::GetSelectedItem() {
	if (selectedItem_ < 0 || selectedItem_ >= static_cast<int>(items_.size())) {
		return nullptr;
	}
	return &items_[selectedItem_];
}

PathPart* PathProfileEditor::GetSelectedPart() {
	Item* item = GetSelectedItem();
	if (!item || selectedPart_ < 0 || selectedPart_ >= static_cast<int>(item->profile.parts.size())) {
		return nullptr;
	}
	return &item->profile.parts[selectedPart_];
}

const PathProfileEditor::Item* PathProfileEditor::FindItem(const std::string& name) const {
	for (const Item& item : items_) {
		if (item.name == name) {
			return &item;
		}
	}
	return nullptr;
}

void PathProfileEditor::SelectItem(int index) {
	selectedItem_ = (index >= 0 && index < static_cast<int>(items_.size())) ? index : -1;
	selectedPart_ = -1;
	partNameBufferOwner_ = -1;
	const Item* item = GetSelectedItem();
	std::snprintf(nameBuffer_, sizeof(nameBuffer_), "%s", item ? item->name.c_str() : "");
}

void PathProfileEditor::CreateItem() {
	Item item;
	item.name = MakeUniqueName("NewProfile", nullptr);
	items_.push_back(std::move(item));
	SelectItem(static_cast<int>(items_.size()) - 1);
}

void PathProfileEditor::DeleteSelectedItem() {
	Item* item = GetSelectedItem();
	if (!item) {
		return;
	}
	if (!item->savedName.empty()) {
		PathProfileIO::Remove(item->savedName);
	}
	SetStatus("削除しました: " + item->name);
	PathProfileEditorLog::Get()->info("Deleted: {}", item->name);
	items_.erase(items_.begin() + selectedItem_);
	SelectItem(std::min(selectedItem_, static_cast<int>(items_.size()) - 1));
}

std::string PathProfileEditor::MakeUniqueName(const std::string& baseName, const Item* ignore) const {
	// ファイル名に使えない文字の置き換えは BezierPath と同じ規則にする
	std::string base = BezierPathIO::SanitizeName(baseName);
	if (baseName.empty()) {
		base = "NewProfile";
	}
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

const PathProfile* PathProfileEditor::GetProfile(const std::string& name) const {
	const Item* item = FindItem(name);
	return item ? &item->profile : nullptr;
}

uint32_t PathProfileEditor::GetRevision(const std::string& name) const {
	const Item* item = FindItem(name);
	return item ? item->revision : 0;
}

std::vector<std::string> PathProfileEditor::GetProfileNames() const {
	std::vector<std::string> names;
	names.reserve(items_.size());
	for (const Item& item : items_) {
		names.push_back(item.name);
	}
	return names;
}

//==============================================================
// 部品
//==============================================================

void PathProfileEditor::AddPart(Item& item, const PathPartEditor& editor) {
	PathPart part;
	editor.InitializePart(part);
	part.name = MakeUniquePartName(item, editor.GetTypeName());
	item.profile.parts.push_back(std::move(part));
	selectedPart_ = static_cast<int>(item.profile.parts.size()) - 1;
}

void PathProfileEditor::DeleteSelectedPart(Item& item) {
	if (selectedPart_ < 0 || selectedPart_ >= static_cast<int>(item.profile.parts.size())) {
		return;
	}
	item.profile.parts.erase(item.profile.parts.begin() + selectedPart_);
	const int count = static_cast<int>(item.profile.parts.size());
	selectedPart_ = count == 0 ? -1 : std::min(selectedPart_, count - 1);
}

void PathProfileEditor::MovePart(Item& item, int from, int to) {
	auto& parts = item.profile.parts;
	const int count = static_cast<int>(parts.size());
	if (from < 0 || from >= count || to < 0 || to >= count || from == to) {
		return;
	}
	PathPart moved = std::move(parts[from]);
	parts.erase(parts.begin() + from);
	parts.insert(parts.begin() + to, std::move(moved));
	selectedPart_ = to;
}

std::string PathProfileEditor::MakeUniquePartName(const Item& item, const std::string& baseName) const {
	for (int i = 1;; ++i) {
		const std::string candidate = baseName + std::to_string(i);
		const bool used = std::any_of(item.profile.parts.begin(), item.profile.parts.end(),
			[&](const PathPart& part) { return part.name == candidate; });
		if (!used) {
			return candidate;
		}
	}
}

//==============================================================
// 更新・編集
//==============================================================

void PathProfileEditor::Update() {
#ifdef USE_IMGUI
	if (statusTimer_ > 0.0f) {
		statusTimer_ -= ImGui::GetIO().DeltaTime;
	}
	HandleShortcuts();
#endif

	for (Item& item : items_) {
		if (!(item.profile == item.revisionSource)) {
			item.revisionSource = item.profile;
			++item.revision;
		}
	}

#ifdef USE_IMGUI
	// 操作が一段落したら Undo 履歴に積む
	if (Item* item = GetSelectedItem()) {
		if (!ImGui::IsAnyItemActive()) {
			CommitIfChanged(*item);
		}
	}
#endif
}

void PathProfileEditor::CommitIfChanged(Item& item) {
	if (item.profile == item.committed) {
		return;
	}
	item.undo.push_back(item.committed);
	if (item.undo.size() > kMaxUndo) {
		item.undo.pop_front();
	}
	item.redo.clear();
	item.committed = item.profile;
}

void PathProfileEditor::Undo(Item& item) {
	CommitIfChanged(item);
	if (item.undo.empty()) {
		return;
	}
	item.redo.push_back(item.profile);
	item.profile = item.undo.back();
	item.undo.pop_back();
	item.committed = item.profile;
	if (selectedPart_ >= static_cast<int>(item.profile.parts.size())) {
		selectedPart_ = -1;
	}
	partNameBufferOwner_ = -1;
}

void PathProfileEditor::Redo(Item& item) {
	if (item.redo.empty()) {
		return;
	}
	item.undo.push_back(item.profile);
	item.profile = item.redo.back();
	item.redo.pop_back();
	item.committed = item.profile;
	if (selectedPart_ >= static_cast<int>(item.profile.parts.size())) {
		selectedPart_ = -1;
	}
	partNameBufferOwner_ = -1;
}

void PathProfileEditor::HandleShortcuts() {
#ifdef USE_IMGUI
	if (!windowFocused_ || ImGui::GetIO().WantTextInput) {
		return;
	}
	if (ImGui::IsKeyChordPressed(ImGuiMod_Ctrl | ImGuiKey_S)) {
		SaveSelected();
	}
	Item* item = GetSelectedItem();
	if (!item) {
		return;
	}
	if (ImGui::IsKeyChordPressed(ImGuiMod_Ctrl | ImGuiKey_Z)) {
		Undo(*item);
	} else if (ImGui::IsKeyChordPressed(ImGuiMod_Ctrl | ImGuiKey_Y) ||
		ImGui::IsKeyChordPressed(ImGuiMod_Ctrl | ImGuiMod_Shift | ImGuiKey_Z)) {
		Redo(*item);
	} else if (ImGui::IsKeyPressed(ImGuiKey_Delete, false)) {
		DeleteSelectedPart(*item);
	}
#endif
}

//==============================================================
// プレビュー
//==============================================================

const BezierFrameLUT* PathProfileEditor::GetPreviewLUT() const {
	if (!bezierEditor_ || previewPath_.empty()) {
		return nullptr;
	}
	return bezierEditor_->GetLUT(previewPath_);
}

float PathProfileEditor::GetPreviewLength() const {
	const BezierFrameLUT* lut = GetPreviewLUT();
	return lut ? lut->GetLength() : manualLength_;
}

void PathProfileEditor::DrawViewport([[maybe_unused]] const Camera* camera, [[maybe_unused]] SHEngine::Screen::Display* display) {
#ifdef USE_IMGUI
	if (!showPreview_) {
		return;
	}
	const Item* item = GetSelectedItem();
	const BezierFrameLUT* lut = GetPreviewLUT();
	if (!item || !lut || lut->IsEmpty()) {
		return;
	}
	if (!projector_.Begin(camera, display)) {
		return;
	}

	PathPartPreviewContext context;
	context.projector = &projector_;
	context.lut = lut;
	context.modelBounds = &modelBounds_;

	projector_.PushClip();
	// 選択中の部品を最後に(上に)描く
	const auto& parts = item->profile.parts;
	for (int pass = 0; pass < 2; ++pass) {
		for (int i = 0; i < static_cast<int>(parts.size()); ++i) {
			const bool selected = i == selectedPart_;
			if (selected != (pass == 1) || !parts[i].enabled) {
				continue;
			}
			if (const PathPartEditor* editor = PathPartEditor::Get(parts[i].type)) {
				context.selected = selected;
				editor->DrawPreview(parts[i], context);
			}
		}
	}
	projector_.PopClip();
#endif
}

//==============================================================
// UI
//==============================================================

void PathProfileEditor::DrawWindow() {
#ifdef USE_IMGUI
	if (ImGui::Begin("PathProfileEditor")) {
		DrawImGui();
	} else {
		windowFocused_ = false;
	}
	ImGui::End();
#endif
}

void PathProfileEditor::DrawImGui() {
#ifdef USE_IMGUI
	windowFocused_ = ImGui::IsWindowFocused(ImGuiFocusedFlags_RootAndChildWindows);

	DrawToolbar();
	ImGui::Separator();

	ImGui::BeginChild("##ProfileLeft", ImVec2(240.0f, 0.0f), ImGuiChildFlags_Borders | ImGuiChildFlags_ResizeX);
	DrawProfileSelector();
	if (Item* item = GetSelectedItem()) {
		DrawHierarchy(*item);
	}
	ImGui::EndChild();
	ImGui::SameLine();

	ImGui::BeginChild("##ProfileRight", ImVec2(0.0f, 0.0f));
	if (Item* item = GetSelectedItem()) {
		DrawInspector(*item);
		DrawPreviewSettings();
		DrawParticleCount(*item);
	} else {
		ImGui::TextDisabled("部品構成を選択するか、「新規」で作成してください");
	}
	ImGui::EndChild();

	// 削除の確認
	if (deletePopupRequested_) {
		ImGui::OpenPopup("部品構成の削除");
		deletePopupRequested_ = false;
	}
	if (ImGui::BeginPopupModal("部品構成の削除", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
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

void PathProfileEditor::DrawToolbar() {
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
	ImGui::BeginDisabled(!item || (item->undo.empty() && item->profile == item->committed));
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

void PathProfileEditor::DrawProfileSelector() {
#ifdef USE_IMGUI
	ImGui::SeparatorText("部品構成");

	const Item* current = GetSelectedItem();
	std::string preview = current ? (current->IsDirty() ? current->name + " *" : current->name) : "(なし)";
	ImGui::SetNextItemWidth(-FLT_MIN);
	if (ImGui::BeginCombo("##Profile", preview.c_str())) {
		for (int i = 0; i < static_cast<int>(items_.size()); ++i) {
			const Item& item = items_[i];
			const std::string label = (item.IsDirty() ? item.name + " *" : item.name) + "##profile" + std::to_string(i);
			if (ImGui::Selectable(label.c_str(), i == selectedItem_)) {
				SelectItem(i);
			}
		}
		ImGui::EndCombo();
	}

	if (ImGui::Button("新規")) {
		CreateItem();
	}
	ImGui::SameLine();
	ImGui::BeginDisabled(!GetSelectedItem());
	if (ImGui::Button("削除##Profile")) {
		deletePopupRequested_ = true;
	}
	ImGui::EndDisabled();

	if (Item* item = GetSelectedItem()) {
		ImGui::SetNextItemWidth(-FLT_MIN);
		ImGui::InputText("##ProfileName", nameBuffer_, sizeof(nameBuffer_));
		if (ImGui::IsItemDeactivatedAfterEdit()) {
			item->name = MakeUniqueName(nameBuffer_, item);
			std::snprintf(nameBuffer_, sizeof(nameBuffer_), "%s", item->name.c_str());
		}
		ImGui::SetItemTooltip("部品構成の名前(保存するファイル名)");
	}
#endif
}

void PathProfileEditor::DrawHierarchy([[maybe_unused]] Item& item) {
#ifdef USE_IMGUI
	ImGui::SeparatorText("ヒエラルキー");

	// 追加するときに種類を選ぶ
	if (ImGui::Button("+ 追加")) {
		ImGui::OpenPopup("AddPart");
	}
	if (ImGui::BeginPopup("AddPart")) {
		for (const PathPartEditor* editor : PathPartEditor::GetAll()) {
			if (ImGui::MenuItem(editor->GetTypeName())) {
				AddPart(item, *editor);
			}
			ImGui::SetItemTooltip("%s", editor->GetDescription());
		}
		ImGui::EndPopup();
	}
	ImGui::SameLine();
	ImGui::BeginDisabled(selectedPart_ < 0);
	if (ImGui::Button("削除##Part")) {
		DeleteSelectedPart(item);
	}
	ImGui::EndDisabled();

	auto& parts = item.profile.parts;
	int moveFrom = -1;
	int moveTo = -1;
	int deleteIndex = -1;

	if (ImGui::TreeNodeEx(item.name.c_str(), ImGuiTreeNodeFlags_DefaultOpen | ImGuiTreeNodeFlags_SpanAvailWidth)) {
		for (int i = 0; i < static_cast<int>(parts.size()); ++i) {
			PathPart& part = parts[i];
			ImGui::PushID(i);

			const std::string label = std::string("[") + ToString(part.type) + "] " + part.name;
			if (!part.enabled) {
				ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled));
			}
			ImGuiTreeNodeFlags flags = ImGuiTreeNodeFlags_Leaf | ImGuiTreeNodeFlags_NoTreePushOnOpen | ImGuiTreeNodeFlags_SpanAvailWidth;
			if (i == selectedPart_) {
				flags |= ImGuiTreeNodeFlags_Selected;
			}
			ImGui::TreeNodeEx("##part", flags, "%s", label.c_str());
			if (!part.enabled) {
				ImGui::PopStyleColor();
			}
			if (ImGui::IsItemClicked(ImGuiMouseButton_Left) || ImGui::IsItemClicked(ImGuiMouseButton_Right)) {
				selectedPart_ = i;
			}

			// ドラッグで並べ替え
			if (ImGui::BeginDragDropSource()) {
				ImGui::SetDragDropPayload(kPartDragPayload, &i, sizeof(int));
				ImGui::TextUnformatted(label.c_str());
				ImGui::EndDragDropSource();
			}
			if (ImGui::BeginDragDropTarget()) {
				if (const ImGuiPayload* payload = ImGui::AcceptDragDropPayload(kPartDragPayload)) {
					moveFrom = *static_cast<const int*>(payload->Data);
					moveTo = i;
				}
				ImGui::EndDragDropTarget();
			}

			// 右クリックメニュー
			if (ImGui::BeginPopupContextItem("PartMenu")) {
				if (ImGui::MenuItem("有効", nullptr, part.enabled)) {
					part.enabled = !part.enabled;
				}
				if (ImGui::MenuItem("上へ", nullptr, false, i > 0)) {
					moveFrom = i;
					moveTo = i - 1;
				}
				if (ImGui::MenuItem("下へ", nullptr, false, i + 1 < static_cast<int>(parts.size()))) {
					moveFrom = i;
					moveTo = i + 1;
				}
				ImGui::Separator();
				if (ImGui::MenuItem("削除")) {
					deleteIndex = i;
				}
				ImGui::EndPopup();
			}

			ImGui::PopID();
		}
		ImGui::TreePop();
	}

	if (parts.empty()) {
		ImGui::TextDisabled("「+ 追加」で部品を作成してください");
	}

	if (moveFrom >= 0 && moveTo >= 0) {
		MovePart(item, moveFrom, moveTo);
	}
	if (deleteIndex >= 0) {
		selectedPart_ = deleteIndex;
		DeleteSelectedPart(item);
	}
#endif
}

void PathProfileEditor::DrawInspector([[maybe_unused]] Item& item) {
#ifdef USE_IMGUI
	PathPart* part = GetSelectedPart();
	if (!part) {
		ImGui::TextDisabled("部品を選択するか、「+ 追加」で作成してください");
		return;
	}
	const PathPartEditor* editor = PathPartEditor::Get(part->type);

	// 共通部分(名前・種類・有効)
	if (partNameBufferOwner_ != selectedPart_) {
		std::snprintf(partNameBuffer_, sizeof(partNameBuffer_), "%s", part->name.c_str());
		partNameBufferOwner_ = selectedPart_;
	}
	ImGui::TextColored(ImVec4(0.6f, 0.85f, 1.0f, 1.0f), "[%s]", ToString(part->type));
	ImGui::SameLine();
	ImGui::SetNextItemWidth(-90.0f);
	ImGui::InputText("##PartName", partNameBuffer_, sizeof(partNameBuffer_));
	if (ImGui::IsItemDeactivatedAfterEdit()) {
		part->name = partNameBuffer_[0] != '\0' ? partNameBuffer_ : MakeUniquePartName(item, ToString(part->type));
		std::snprintf(partNameBuffer_, sizeof(partNameBuffer_), "%s", part->name.c_str());
	}
	ImGui::SameLine();
	ImGui::Checkbox("有効", &part->enabled);

	if (!editor) {
		ImGui::TextDisabled("この種類のエディタがありません");
		return;
	}

	PathPartEditContext context;
	context.textureManager = textureManager_;
	context.modelManager = modelManager_;
	context.modelNames = &modelNames_;
	context.modelBounds = &modelBounds_;
	context.clipboard = &clipboard_;
	context.previewLength = GetPreviewLength();

	ImGui::PushID(selectedPart_);
	editor->DrawInspector(*part, context);
	ImGui::PopID();
#endif
}

void PathProfileEditor::DrawPreviewSettings() {
#ifdef USE_IMGUI
	ImGui::SeparatorText("プレビュー");

	const char* kManual = "(なし: 長さを手入力)";
	if (!previewPath_.empty() && bezierEditor_ && !bezierEditor_->GetLUT(previewPath_)) {
		previewPath_.clear();	// パスが削除・改名された
	}
	if (ImGui::BeginCombo("パス", previewPath_.empty() ? kManual : previewPath_.c_str())) {
		if (ImGui::Selectable(kManual, previewPath_.empty())) {
			previewPath_.clear();
		}
		if (bezierEditor_) {
			for (const std::string& name : bezierEditor_->GetPathNames()) {
				if (ImGui::Selectable(name.c_str(), name == previewPath_)) {
					previewPath_ = name;
				}
			}
		}
		ImGui::EndCombo();
	}
	if (previewPath_.empty()) {
		ImGui::DragFloat("長さ (m)", &manualLength_, 0.1f, 0.0f, FLT_MAX, "%.2f");
		manualLength_ = std::max(manualLength_, 0.0f);
	} else {
		ImGui::Text("長さ %.2f m", GetPreviewLength());
		ImGui::SameLine();
		ImGui::Checkbox("3D に表示", &showPreview_);
	}
	ImGui::InputInt("上限 (パーティクル数)", &capacity_, 1024, 65536);
	capacity_ = std::max(capacity_, 1);
	if (ImGui::SmallButton("モデル一覧を更新")) {
		modelNames_ = SHEngine::ModelManager::SearchModelNames();
	}
#endif
}

void PathProfileEditor::DrawParticleCount([[maybe_unused]] Item& item) {
#ifdef USE_IMGUI
	ImGui::SeparatorText("パーティクル使用数");

	const float length = GetPreviewLength();
	uint64_t total = 0;
	uint64_t fixedCount = 0;	// 全長に追従しない部品の数(長さを変えても変わらない)
	float perMeter = 0.0f;

	if (ImGui::BeginTable("ParticleCount", 4, ImGuiTableFlags_BordersInnerH | ImGuiTableFlags_RowBg | ImGuiTableFlags_SizingStretchProp)) {
		ImGui::TableSetupColumn("部品");
		ImGui::TableSetupColumn("種類");
		ImGui::TableSetupColumn("内訳");
		ImGui::TableSetupColumn("個数");
		ImGui::TableHeadersRow();

		for (int i = 0; i < static_cast<int>(item.profile.parts.size()); ++i) {
			const PathPart& part = item.profile.parts[i];
			const uint32_t count = part.GetParticleCount(length);
			total += count;
			perMeter += part.GetParticlesPerMeter();
			if (!part.range.followLength) {
				fixedCount += count;
			}

			ImGui::TableNextRow();
			if (!part.enabled) {
				ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled));
			}
			ImGui::TableSetColumnIndex(0);
			ImGui::PushID(i);
			if (ImGui::Selectable(part.name.c_str(), i == selectedPart_, ImGuiSelectableFlags_SpanAllColumns)) {
				selectedPart_ = i;
			}
			ImGui::PopID();
			ImGui::TableSetColumnIndex(1);
			ImGui::TextUnformatted(ToString(part.type));
			ImGui::TableSetColumnIndex(2);
			float begin = 0.0f;
			float end = 0.0f;
			part.range.Resolve(length, begin, end);
			if (!part.enabled) {
				ImGui::TextUnformatted("無効");
			} else if (part.type == PathPartType::kContinuous) {
				ImGui::Text("%.2f m × %.0f /m", end - begin, part.particle.perMeter);
			} else {
				ImGui::Text("%u 個 × %u /個", part.GetInstanceCount(length), part.particle.perInstance);
			}
			ImGui::TableSetColumnIndex(3);
			ImGui::Text("%u", count);
			if (!part.enabled) {
				ImGui::PopStyleColor();
			}
		}
		ImGui::EndTable();
	}

	const uint64_t capacity = static_cast<uint64_t>(capacity_);
	const float fraction = static_cast<float>(static_cast<double>(total) / static_cast<double>(capacity));
	char overlay[64];
	std::snprintf(overlay, sizeof(overlay), "%llu / %llu (%.0f%%)",
		static_cast<unsigned long long>(total), static_cast<unsigned long long>(capacity), fraction * 100.0f);
	const bool over = total > capacity;
	if (over) {
		ImGui::PushStyleColor(ImGuiCol_PlotHistogram, ImVec4(0.9f, 0.3f, 0.3f, 1.0f));
	}
	ImGui::ProgressBar(std::min(fraction, 1.0f), ImVec2(-FLT_MIN, 0.0f), overlay);
	if (over) {
		ImGui::PopStyleColor();
		ImGui::TextColored(ImVec4(1.0f, 0.4f, 0.4f, 1.0f), "上限を %llu 個超えています", static_cast<unsigned long long>(total - capacity));
	}

	// 曲線を伸ばしたときの目安
	ImGui::Text("1m あたり %.0f 個", perMeter);
	if (perMeter > 0.0f) {
		if (fixedCount >= capacity) {
			ImGui::TextDisabled("全長に追従しない部品だけで上限に達しています");
		} else {
			const double maxLength = static_cast<double>(capacity - fixedCount) / static_cast<double>(perMeter);
			ImGui::Text("この上限で作れる最大の長さ %.1f m", maxLength);
		}
	} else {
		ImGui::TextDisabled("全長に追従する部品がないので、長さを変えても数は変わりません");
	}
#endif
}
