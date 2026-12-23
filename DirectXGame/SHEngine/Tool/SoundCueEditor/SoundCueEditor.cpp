#include "SoundCueEditor.h"
#include "Data/SoundCueAssetIO.h"
#include "SoundCueEditorLog.h"
#include <Tool/AssetFile/AssetFile.h>
#include <Tool/CurveEditor/Data/CurveAssetIO.h>

#include <algorithm>
#include <cmath>
#include <cstdio>

#ifdef USE_IMGUI
#include <imgui/imgui.h>
#endif

namespace {

	// 音のファイルを探す場所。原本が無い環境では変換済みだけがある
	const std::string kOriginalAudioRoot = "Assets/Audio/";
	const std::string kEncodedAudioRoot = "Compiled/Audio/";
	const std::string kEncodedSuffix = ".dat";

	/// @brief prefix で始まっていれば取り除く
	bool RemovePrefix(std::string& text, const std::string& prefix) {
		if (text.rfind(prefix, 0) != 0) return false;
		text.erase(0, prefix.size());
		return true;
	}

#ifdef USE_IMGUI
	constexpr float kTimelineHeight = 64.0f;
	constexpr float kCueHalfSize = 6.0f;		// ひし形の半分の大きさ [px]
	constexpr float kCueHitRadius = 8.0f;		// 押したときに当たったとみなす距離 [px]

	constexpr ImU32 kTimelineBackColor = IM_COL32(35, 35, 40, 255);
	constexpr ImU32 kGridColor = IM_COL32(70, 70, 80, 255);
	constexpr ImU32 kOutsideColor = IM_COL32(0, 0, 0, 90);
	constexpr ImU32 kCueColor = IM_COL32(90, 170, 245, 255);
	constexpr ImU32 kSelectedCueColor = IM_COL32(245, 205, 80, 255);
	constexpr ImU32 kPlayheadColor = IM_COL32(235, 80, 80, 255);
#endif
}

//==============================================================
// 生成・破棄
//==============================================================

SoundCueEditor::SoundCueEditor(const std::string& categoryName)
	: categoryName_(CurveAssetIO::SanitizeName(categoryName)) {
	if (categoryName_ != categoryName) {
		SoundCueEditorLog::Get()->warn("Category name \"{}\" was changed to \"{}\"", categoryName, categoryName_);
	}
	LoadAll();
	RefreshSoundFiles();
	if (!items_.empty()) {
		SelectItem(0);
	}
	SoundCueEditorLog::Get()->info("SoundCueEditor [{}] initialized: {} item(s) in {}",
		categoryName_, items_.size(), SoundCueAssetIO::GetDirectory(categoryName_));
}

SoundCueEditor::~SoundCueEditor() {
	for (const Item& item : items_) {
		if (item.IsDirty()) {
			SoundCueEditorLog::Get()->warn("SoundCueEditor [{}]: \"{}\" was closed without saving", categoryName_, item.name);
		}
	}
}

//==============================================================
// ファイル
//==============================================================

void SoundCueEditor::LoadAll() {
	items_.clear();
	for (const std::string& name : SoundCueAssetIO::ListItems(categoryName_)) {
		SoundCueAsset asset;
		if (!SoundCueAssetIO::Load(asset, categoryName_, name)) {
			SetStatus("読み込めませんでした: " + name);
			continue;
		}
		Item item;
		item.name = name;
		item.savedName = name;
		item.asset = asset;
		item.savedAsset = asset;
		item.committed = asset;
		items_.push_back(std::move(item));
	}
}

bool SoundCueEditor::SaveItem(Item& item) {
	item.asset.Sort();
	if (!SoundCueAssetIO::Save(item.asset, categoryName_, item.name)) {
		SetStatus("保存できませんでした: " + item.name);
		return false;
	}
	item.savedName = item.name;
	item.savedAsset = item.asset;
	const std::string path = SoundCueAssetIO::GetDirectory(categoryName_) + item.name + SoundCueAssetIO::kExtension;
	SetStatus("保存しました: " + path);
	SoundCueEditorLog::Get()->info("Saved: {}", path);
	return true;
}

void SoundCueEditor::RefreshSoundFiles() {
	soundFiles_.clear();
	for (std::string path : SHEngine::AssetFile::Search(kOriginalAudioRoot, { ".wav", ".mp3" })) {
		if (RemovePrefix(path, kOriginalAudioRoot)) {
			SHEngine::AssetFile::AddUnique(soundFiles_, path);
		}
	}
	for (std::string path : SHEngine::AssetFile::Search(kEncodedAudioRoot, { ".wav.dat", ".mp3.dat" })) {
		if (RemovePrefix(path, kEncodedAudioRoot)) {
			path.resize(path.size() - kEncodedSuffix.size());
			SHEngine::AssetFile::AddUnique(soundFiles_, path);
		}
	}
	std::sort(soundFiles_.begin(), soundFiles_.end());
}

void SoundCueEditor::SetStatus(const std::string& message) {
	statusMessage_ = message;
	statusTimer_ = 4.0f;
}

bool SoundCueEditor::SaveSelected() {
	Item* item = GetSelectedItem();
	return item ? SaveItem(*item) : false;
}

void SoundCueEditor::SaveAll() {
	for (Item& item : items_) {
		if (item.IsDirty()) {
			SaveItem(item);
		}
	}
}

//==============================================================
// アイテム
//==============================================================

SoundCueEditor::Item* SoundCueEditor::GetSelectedItem() {
	if (selectedItem_ < 0 || selectedItem_ >= static_cast<int>(items_.size())) {
		return nullptr;
	}
	return &items_[selectedItem_];
}

int SoundCueEditor::FindItem(const std::string& name) const {
	for (int i = 0; i < static_cast<int>(items_.size()); ++i) {
		if (items_[i].name == name) return i;
	}
	return -1;
}

void SoundCueEditor::SelectItem(int index) {
	selectedItem_ = index;
	selectedCueId_ = SoundCueAsset::kNoId;
	draggingCueId_ = SoundCueAsset::kNoId;
	isScrubbing_ = false;
	StopPreview();
}

std::string SoundCueEditor::MakeUniqueName(const std::string& baseName) const {
	if (FindItem(baseName) < 0) {
		return baseName;
	}
	for (int i = 1;; ++i) {
		const std::string name = baseName + "_" + std::to_string(i);
		if (FindItem(name) < 0) return name;
	}
}

void SoundCueEditor::EnsureItem(const std::string& itemName) {
	const int index = FindItem(itemName);
	if (index >= 0) {
		SelectItem(index);
		return;
	}
	Item item;
	item.name = itemName;
	items_.push_back(std::move(item));
	SelectItem(static_cast<int>(items_.size()) - 1);
	SoundCueEditorLog::Get()->info("SoundCueEditor [{}]: created empty item \"{}\" (not saved yet)", categoryName_, itemName);
}

const SoundCueAsset* SoundCueEditor::GetAsset(const std::string& itemName) const {
	const int index = FindItem(itemName);
	return index < 0 ? nullptr : &items_[index].asset;
}

//==============================================================
// Undo / Redo
//==============================================================

void SoundCueEditor::CommitIfChanged(Item& item) {
	if (item.asset == item.committed) {
		return;
	}
	item.undo.push_back(item.committed);
	if (item.undo.size() > kMaxUndo) {
		item.undo.pop_front();
	}
	item.redo.clear();
	item.committed = item.asset;
}

void SoundCueEditor::Undo(Item& item) {
	CommitIfChanged(item);
	if (item.undo.empty()) {
		return;
	}
	item.redo.push_back(item.asset);
	item.asset = item.undo.back();
	item.undo.pop_back();
	item.committed = item.asset;
	draggingCueId_ = SoundCueAsset::kNoId;
	if (!item.asset.FindCue(selectedCueId_)) selectedCueId_ = SoundCueAsset::kNoId;
}

void SoundCueEditor::Redo(Item& item) {
	CommitIfChanged(item);
	if (item.redo.empty()) {
		return;
	}
	item.undo.push_back(item.asset);
	item.asset = item.redo.back();
	item.redo.pop_back();
	item.committed = item.asset;
	draggingCueId_ = SoundCueAsset::kNoId;
	if (!item.asset.FindCue(selectedCueId_)) selectedCueId_ = SoundCueAsset::kNoId;
}

//==============================================================
// 時刻
//==============================================================

void SoundCueEditor::SetExternalTime(float time) {
	hasExternalTime_ = true;
	externalTime_ = time;
	// 外で鳴っている間に、エディタの試し再生まで鳴らさない
	StopPreview();
}

bool SoundCueEditor::ConsumeSeekRequest(float& outTime) {
	if (!hasSeekRequest_) {
		return false;
	}
	hasSeekRequest_ = false;
	outTime = seekRequestTime_;
	return true;
}

float SoundCueEditor::GetPlayheadTime() const {
	return hasExternalTime_ ? externalTime_ : previewTime_;
}

float SoundCueEditor::GetTimelineLength(const Item& item) const {
	return std::max({ item.asset.duration, durationHint_, 0.1f });
}

void SoundCueEditor::SeekTo(float time) {
	if (hasExternalTime_) {
		hasSeekRequest_ = true;
		seekRequestTime_ = time;
		return;
	}
	previewTime_ = time;
	preview_.Seek(time);
}

void SoundCueEditor::StopPreview() {
	isPreviewPlaying_ = false;
}

void SoundCueEditor::UpdatePreview(float deltaTime) {
	Item* item = GetSelectedItem();
	if (!item || !isPreviewPlaying_) {
		return;
	}
	// 編集した内容をすぐ聞けるように、変わっていたら差し替える
	if (!(preview_.GetAsset() == item->asset)) {
		const float time = preview_.GetTime();
		preview_.SetAsset(item->asset);
		preview_.Seek(time);
	}
	previewTime_ += deltaTime;
	preview_.Update(previewTime_);
	if (previewTime_ >= GetTimelineLength(*item)) {
		previewTime_ = GetTimelineLength(*item);
		StopPreview();
	}
}

//==============================================================
// 更新
//==============================================================

void SoundCueEditor::Update(float deltaTime) {
	// 前のフレームの外の時刻は忘れる。このあと SetExternalTime が呼ばれれば、描くときに使われる
	hasExternalTime_ = false;

	if (statusTimer_ > 0.0f) {
		statusTimer_ -= deltaTime;
	}

#ifdef USE_IMGUI
	// ウィンドウを閉じたままマウスを離しても、ドラッグを終わらせる
	if (!ImGui::IsMouseDown(ImGuiMouseButton_Left)) {
		if (draggingCueId_ != SoundCueAsset::kNoId) {
			if (Item* item = GetSelectedItem()) item->asset.Sort();
		}
		draggingCueId_ = SoundCueAsset::kNoId;
		isScrubbing_ = false;
	}
	// 操作が一段落したら Undo の履歴に積む
	if (Item* item = GetSelectedItem()) {
		if (!ImGui::IsAnyItemActive() && draggingCueId_ == SoundCueAsset::kNoId) {
			CommitIfChanged(*item);
		}
	}
#endif

	UpdatePreview(deltaTime);
}

void SoundCueEditor::AddCueAt(Item& item, float time) {
	SoundCue cue;
	cue.time = std::max(time, 0.0f);
	// 選んでいるキューと同じ音で置く (続けて同じ音を並べやすい)
	if (const SoundCue* selected = item.asset.FindCue(selectedCueId_)) {
		cue.soundPath = selected->soundPath;
		cue.volume = selected->volume;
		cue.pitch = selected->pitch;
	} else if (!soundFiles_.empty()) {
		cue.soundPath = soundFiles_.front();
	}
	selectedCueId_ = item.asset.AddCue(cue);
	item.asset.Sort();
}

//==============================================================
// ImGui
//==============================================================

void SoundCueEditor::DrawWindow() {
#ifdef USE_IMGUI
	const std::string title = "Sound Cue Editor [" + categoryName_ + "]###SoundCueEditor_" + categoryName_;
	if (ImGui::Begin(title.c_str())) {
		DrawImGui();
	}
	ImGui::End();
#endif
}

#ifdef USE_IMGUI

void SoundCueEditor::DrawImGui() {
	ImGui::PushID(this);
	Item* item = GetSelectedItem();
	DrawToolbar(item);
	item = GetSelectedItem();	// 新しく作ったときに変わる
	if (item) {
		DrawPlayback(*item);
		DrawTimeline(*item);
		DrawCueInspector(*item);
		DrawCueList(*item);
	} else {
		ImGui::TextDisabled("アイテムがありません。名前を入れて「新しく作る」を押してください");
	}
	ImGui::PopID();
}

void SoundCueEditor::DrawToolbar(Item* item) {
	// ---- アイテムを選ぶ ----
	const std::string preview = item ? (item->name + (item->IsDirty() ? " *" : "")) : "(なし)";
	ImGui::SetNextItemWidth(200.0f);
	if (ImGui::BeginCombo("アイテム", preview.c_str())) {
		for (int i = 0; i < static_cast<int>(items_.size()); ++i) {
			const std::string label = items_[i].name + (items_[i].IsDirty() ? " *" : "");
			if (ImGui::Selectable(label.c_str(), i == selectedItem_)) {
				SelectItem(i);
			}
		}
		ImGui::EndCombo();
	}
	ImGui::SameLine();
	ImGui::SetNextItemWidth(140.0f);
	ImGui::InputText("##NewItemName", newItemName_, sizeof(newItemName_));
	ImGui::SameLine();
	if (ImGui::Button("新しく作る")) {
		EnsureItem(MakeUniqueName(CurveAssetIO::SanitizeName(newItemName_)));
	}

	item = GetSelectedItem();

	// ---- 保存と Undo ----
	ImGui::BeginDisabled(!item);
	if (ImGui::Button("保存") && item) SaveItem(*item);
	ImGui::EndDisabled();
	ImGui::SameLine();
	if (ImGui::Button("すべて保存")) SaveAll();
	ImGui::SameLine();
	ImGui::BeginDisabled(!item || (item->undo.empty() && item->asset == item->committed));
	if (ImGui::Button("元に戻す") && item) Undo(*item);
	ImGui::EndDisabled();
	ImGui::SameLine();
	ImGui::BeginDisabled(!item || item->redo.empty());
	if (ImGui::Button("やり直す") && item) Redo(*item);
	ImGui::EndDisabled();
	ImGui::SameLine();
	if (ImGui::Button("音の一覧を更新")) RefreshSoundFiles();
	if (statusTimer_ > 0.0f && !statusMessage_.empty()) {
		ImGui::TextDisabled("%s", statusMessage_.c_str());
	}
}

void SoundCueEditor::DrawPlayback(Item& item) {
	ImGui::SeparatorText("再生");
	if (hasExternalTime_) {
		ImGui::Text("ゲームの時刻に合わせています: %.2f 秒", externalTime_);
		ImGui::SetItemTooltip("タイムラインを押すと、ゲームの時刻をそこへ動かします");
	} else {
		if (ImGui::Button(isPreviewPlaying_ ? "一時停止" : "再生")) {
			if (isPreviewPlaying_) {
				StopPreview();
			} else {
				if (previewTime_ >= GetTimelineLength(item)) previewTime_ = 0.0f;
				preview_.SetAsset(item.asset);
				// 0 秒から始めるときは、0 秒ちょうどのキューも鳴らす
				if (previewTime_ <= 0.0f) {
					preview_.Reset();
				} else {
					preview_.Seek(previewTime_);
				}
				isPreviewPlaying_ = true;
			}
		}
		ImGui::SameLine();
		if (ImGui::Button("最初へ")) {
			StopPreview();
			previewTime_ = 0.0f;
		}
		ImGui::SameLine();
		ImGui::Text("%.2f 秒", previewTime_);
	}

	ImGui::SetNextItemWidth(120.0f);
	ImGui::DragFloat("長さ", &item.asset.duration, 0.05f, 0.1f, 600.0f, "%.2f 秒", ImGuiSliderFlags_AlwaysClamp);
	if (durationHint_ > 0.0f) {
		ImGui::SameLine();
		ImGui::TextDisabled("(演出の長さ %.2f 秒)", durationHint_);
	}
	ImGui::TextDisabled("左クリック: 選ぶ・ドラッグで動かす / 空いている所: 時刻を動かす / 右クリック: キューを置く");
}

void SoundCueEditor::DrawTimeline(Item& item) {
	const float length = GetTimelineLength(item);
	const ImVec2 origin = ImGui::GetCursorScreenPos();
	const float width = std::max(ImGui::GetContentRegionAvail().x, 100.0f);
	const ImVec2 size(width, kTimelineHeight);
	const float centerY = origin.y + kTimelineHeight * 0.6f;

	auto timeToX = [&](float time) { return origin.x + time / length * width; };
	auto xToTime = [&](float x) { return std::clamp((x - origin.x) / width * length, 0.0f, length); };

	ImGui::InvisibleButton("Timeline", size, ImGuiButtonFlags_MouseButtonLeft | ImGuiButtonFlags_MouseButtonRight);
	const bool hovered = ImGui::IsItemHovered();
	const ImVec2 mouse = ImGui::GetIO().MousePos;

	// ---- 当たったキューを探す ----
	uint32_t hoveredCueId = SoundCueAsset::kNoId;
	if (hovered) {
		float bestDistance = kCueHitRadius;
		for (const SoundCue& cue : item.asset.GetCues()) {
			const float distance = std::abs(timeToX(cue.time) - mouse.x);
			if (distance <= bestDistance) {
				bestDistance = distance;
				hoveredCueId = cue.id;
			}
		}
	}

	// ---- 操作 ----
	if (hovered && ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
		if (hoveredCueId != SoundCueAsset::kNoId) {
			selectedCueId_ = hoveredCueId;
			draggingCueId_ = hoveredCueId;
		} else {
			isScrubbing_ = true;
		}
	}
	if (draggingCueId_ != SoundCueAsset::kNoId) {
		if (SoundCue* cue = item.asset.FindCue(draggingCueId_)) {
			cue->time = xToTime(mouse.x);
		}
	} else if (isScrubbing_) {
		SeekTo(xToTime(mouse.x));
	}
	if (hovered && ImGui::IsMouseClicked(ImGuiMouseButton_Right)) {
		AddCueAt(item, xToTime(mouse.x));
	}

	// ---- 描画 ----
	ImDrawList* drawList = ImGui::GetWindowDrawList();
	const ImVec2 end(origin.x + width, origin.y + kTimelineHeight);
	drawList->AddRectFilled(origin, end, kTimelineBackColor);

	// 1秒ごとの目盛り。長いときは間引く
	const float step = length > 60.0f ? 10.0f : (length > 20.0f ? 5.0f : 1.0f);
	for (float t = 0.0f; t <= length + 0.001f; t += step) {
		const float x = timeToX(t);
		drawList->AddLine(ImVec2(x, origin.y), ImVec2(x, end.y), kGridColor);
		char label[16];
		std::snprintf(label, sizeof(label), "%.0f", t);
		drawList->AddText(ImVec2(x + 2.0f, origin.y + 1.0f), kGridColor, label);
	}
	// アセットの長さより後ろ (演出の長さだけある所) は暗くする
	if (item.asset.duration < length) {
		drawList->AddRectFilled(ImVec2(timeToX(item.asset.duration), origin.y), end, kOutsideColor);
	}

	for (const SoundCue& cue : item.asset.GetCues()) {
		const float x = timeToX(cue.time);
		const bool selected = cue.id == selectedCueId_;
		const float half = kCueHalfSize * (cue.id == hoveredCueId ? 1.3f : 1.0f);
		const ImU32 color = selected ? kSelectedCueColor : kCueColor;
		drawList->AddQuadFilled(ImVec2(x, centerY - half), ImVec2(x + half, centerY),
			ImVec2(x, centerY + half), ImVec2(x - half, centerY), color);
	}

	const float playheadX = timeToX(std::clamp(GetPlayheadTime(), 0.0f, length));
	drawList->AddLine(ImVec2(playheadX, origin.y), ImVec2(playheadX, end.y), kPlayheadColor, 2.0f);

	if (hoveredCueId != SoundCueAsset::kNoId && draggingCueId_ == SoundCueAsset::kNoId) {
		if (const SoundCue* cue = item.asset.FindCue(hoveredCueId)) {
			ImGui::SetTooltip("%.2f 秒  %s", cue->time, cue->soundPath.c_str());
		}
	}
}

void SoundCueEditor::DrawCueInspector(Item& item) {
	ImGui::SeparatorText("選んでいるキュー");
	if (ImGui::Button("再生位置に置く")) {
		AddCueAt(item, GetPlayheadTime());
	}

	SoundCue* cue = item.asset.FindCue(selectedCueId_);
	if (!cue) {
		ImGui::TextDisabled("キューを選んでいません");
		return;
	}

	if (ImGui::DragFloat("時刻", &cue->time, 0.01f, 0.0f, 600.0f, "%.2f 秒", ImGuiSliderFlags_AlwaysClamp)) {
		item.asset.Sort();
		cue = item.asset.FindCue(selectedCueId_);	// 並べ直したので探し直す
	}

	if (ImGui::BeginCombo("音", cue->soundPath.empty() ? "(なし)" : cue->soundPath.c_str())) {
		for (const std::string& file : soundFiles_) {
			if (ImGui::Selectable(file.c_str(), file == cue->soundPath)) {
				cue->soundPath = file;
			}
		}
		ImGui::EndCombo();
	}
	ImGui::DragFloat("音量", &cue->volume, 0.01f, 0.0f, 4.0f, "%.2f", ImGuiSliderFlags_AlwaysClamp);
	ImGui::DragFloat("ピッチ", &cue->pitch, 0.01f, 0.25f, SHEngine::kSoundMaxPitch, "%.2f", ImGuiSliderFlags_AlwaysClamp);
	ImGui::SetItemTooltip("2.0 で1オクターブ上・長さ半分");

	ImGui::BeginDisabled(cue->soundPath.empty());
	if (ImGui::Button("この音を鳴らす")) {
		SHEngine::Sound::QuickPlay(cue->soundPath, { .volume = cue->volume, .pitch = cue->pitch });
	}
	ImGui::EndDisabled();
	ImGui::SameLine();
	if (ImGui::Button("このキューを消す")) {
		item.asset.RemoveCue(selectedCueId_);
		selectedCueId_ = SoundCueAsset::kNoId;
	}
}

void SoundCueEditor::DrawCueList(Item& item) {
	ImGui::SeparatorText("キューの一覧");
	if (item.asset.GetCues().empty()) {
		ImGui::TextDisabled("まだありません");
		return;
	}
	constexpr ImGuiTableFlags kFlags = ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerV | ImGuiTableFlags_SizingStretchProp;
	if (!ImGui::BeginTable("Cues", 3, kFlags)) {
		return;
	}
	ImGui::TableSetupColumn("時刻", ImGuiTableColumnFlags_WidthFixed, 70.0f);
	ImGui::TableSetupColumn("音");
	ImGui::TableSetupColumn("音量", ImGuiTableColumnFlags_WidthFixed, 50.0f);
	ImGui::TableHeadersRow();
	for (const SoundCue& cue : item.asset.GetCues()) {
		ImGui::PushID(static_cast<int>(cue.id));
		ImGui::TableNextRow();
		ImGui::TableNextColumn();
		char label[32];
		std::snprintf(label, sizeof(label), "%.2f 秒", cue.time);
		if (ImGui::Selectable(label, cue.id == selectedCueId_, ImGuiSelectableFlags_SpanAllColumns)) {
			selectedCueId_ = cue.id;
		}
		ImGui::TableNextColumn();
		ImGui::TextUnformatted(cue.soundPath.empty() ? "(なし)" : cue.soundPath.c_str());
		ImGui::TableNextColumn();
		ImGui::Text("%.2f", cue.volume);
		ImGui::PopID();
	}
	ImGui::EndTable();
}

#else

void SoundCueEditor::DrawImGui() {}
void SoundCueEditor::DrawToolbar(Item*) {}
void SoundCueEditor::DrawPlayback(Item&) {}
void SoundCueEditor::DrawTimeline(Item&) {}
void SoundCueEditor::DrawCueList(Item&) {}
void SoundCueEditor::DrawCueInspector(Item&) {}

#endif
