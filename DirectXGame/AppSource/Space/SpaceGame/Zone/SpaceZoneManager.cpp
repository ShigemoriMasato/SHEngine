#include "SpaceZoneManager.h"
#include <Camera/Camera.h>
#include <Space/SpaceGame/Player/SpacePlayer.h>
#include <Space/SpaceGame/Common/SpaceInput.h>
#include <Utility/MatrixFactory.h>
#include <algorithm>
#include <cfloat>
#include <cstring>
#include <limits>
#include <imgui/imgui.h>
#include <imgui/ImGuizmo.h>

void SpaceZoneManager::Initialize(const ZoneContext& baseContext, const ModelData* dotModel, const Vector3& origin) {
	baseContext_ = baseContext;
	origin_ = origin;
	renderer_.Initialize(dotModel);

	// 読み込めなければ空のまま(全ゾーンがコードの既定値になる)
	SpaceZoneLayoutFile::Load(loadedLayouts_);
}

bool SpaceZoneManager::AddZone(const std::string& name, const SpaceZoneLayout& defaultLayout, EventCreator creator) {
	if (FindEntry(name) || !creator) {
		return false;
	}

	auto entry = std::make_unique<Entry>();
	entry->name = name;
	entry->defaultLayout = defaultLayout;
	entry->defaultLayout.Validate(SpaceZoneLayout{});
	entry->layout = entry->defaultLayout;
	entry->creator = std::move(creator);
	entry->registrationOrder = static_cast<uint32_t>(entries_.size());
	for (const auto& loaded : loadedLayouts_) {
		if (loaded.name == name) {
			entry->layout = loaded.layout;
			entry->layout.Validate(entry->defaultLayout);
			break;
		}
	}

	Entry* raw = entry.get();
	entries_.push_back(std::move(entry));
	instances_.push_back(MakeInstance(raw));
	SortEntriesByFileOrder();
	return true;
}

void SpaceZoneManager::Update(float deltaTime, const SpaceInput& input) {
	// ================- 実行中のイベント -================
	// (このフレームに開始したイベントはまだ running_ に入っていないので、Update は次のフレームから)
	if (running_ && !running_->destroyRequested) {
		if (running_->event->Update(deltaTime) == ZoneEventResult::Finish) {
			Finish(*running_);
		}
	}

	// ================- クールダウン -================
	for (auto& instance : instances_) {
		if (instance->state != ZoneState::Cooldown) {
			continue;
		}
		instance->cooldownTimer -= deltaTime;
		if (instance->cooldownTimer <= 0.0f) {
			instance->cooldownTimer = 0.0f;
			instance->state = ZoneState::Idle;
		}
	}

	// ================- Interact -================
	candidate_ = nullptr;
	if (!running_ && baseContext_.player) {
		const Vector3& playerPosition = baseContext_.player->GetPosition();
		float bestDistance = std::numeric_limits<float>::max();
		for (auto& instance : instances_) {
			if (instance->state != ZoneState::Idle || instance->destroyRequested) {
				continue;
			}
			const SpaceZoneLayout& layout = instance->entry->layout;
			if (!layout.Contains(playerPosition)) {
				continue;
			}
			// 重なっている場合は中心(水平)に近いほうを優先する
			const float dx = playerPosition.x - layout.position.x;
			const float dz = playerPosition.z - layout.position.z;
			const float distance = dx * dx + dz * dz;
			if (distance < bestDistance) {
				bestDistance = distance;
				candidate_ = instance.get();
			}
		}

		if (candidate_ && input.interact) {
			Start(*candidate_);
			candidate_ = nullptr;
		}
	}

	FlushDestroyed();
	UpdateRenderer();
}

void SpaceZoneManager::Draw(DCC* dcc, const Camera* camera) {
	renderer_.Draw(dcc, camera);
	if (running_ && running_->event) {
		running_->event->Draw(dcc, camera);
	}
}

void SpaceZoneManager::DrawImGui() {
	if (running_ && running_->event) {
		running_->event->DrawImGui();
	}
}

void SpaceZoneManager::DrawEditorImGui() {
#ifdef USE_IMGUI
	// ================- 状態 -================
	ImGui::Text("Running  : %s", running_ ? running_->entry->name.c_str() : "-");
	ImGui::Text("Candidate: %s", candidate_ ? candidate_->entry->name.c_str() : "-");

	// ================- 一覧 -================
	ImGui::SeparatorText("Zones (guide order)");
	if (ImGui::BeginListBox("##Zones", ImVec2(-FLT_MIN, 8.0f * ImGui::GetTextLineHeightWithSpacing()))) {
		for (int i = 0; i < static_cast<int>(entries_.size()); ++i) {
			const Entry* entry = entries_[i].get();
			const Instance* instance = FindInstance(entry);
			const char* state = instance ? ToString(instance->state) : "Destroyed";
			const std::string label = std::to_string(i) + ": " + entry->name + " (" + state + ")";
			if (ImGui::Selectable(label.c_str(), selected_ == i)) {
				selected_ = i;
			}
		}
		ImGui::EndListBox();
	}

	if (ImGui::Button("Sort By Distance")) {
		SortEntriesByDistance();
		selected_ = -1;
	}
	ImGui::SetItemTooltip("Sort by horizontal distance from the player's start position");
	ImGui::SameLine();
	if (ImGui::Button("Respawn All")) {
		RespawnAll();
	}

	// ================- 選択中 -================
	if (selected_ >= 0 && selected_ < static_cast<int>(entries_.size())) {
		Entry* entry = entries_[selected_].get();
		ImGui::SeparatorText(entry->name.c_str());

		ImGui::BeginDisabled(selected_ == 0);
		if (ImGui::ArrowButton("##Up", ImGuiDir_Up)) {
			std::swap(entries_[selected_], entries_[selected_ - 1]);
			--selected_;
		}
		ImGui::EndDisabled();
		ImGui::SameLine();
		ImGui::BeginDisabled(selected_ + 1 >= static_cast<int>(entries_.size()));
		if (ImGui::ArrowButton("##Down", ImGuiDir_Down)) {
			std::swap(entries_[selected_], entries_[selected_ + 1]);
			++selected_;
		}
		ImGui::EndDisabled();

		// 並べ替えで entry の指す先は変わらない(unique_ptr の入れ替えのため)
		ImGui::PushID(entry);
		if (entry->layout.DrawImGui()) {
			entry->layout.Validate(entry->defaultLayout);
		}
		if (ImGui::Button("Place At Player") && baseContext_.player) {
			entry->layout.position = baseContext_.player->GetPosition();
		}
		ImGui::SameLine();
		if (ImGui::Button("Reset To Default")) {
			entry->layout = entry->defaultLayout;
		}

		Instance* instance = FindInstance(entry);
		if (instance) {
			if (instance->state == ZoneState::Cooldown) {
				ImGui::Text("Cooldown: %.2f", instance->cooldownTimer);
			}
			if (ImGui::Button("Destroy Instance")) {
				instance->destroyRequested = true;
			}
		} else {
			if (ImGui::Button("Respawn")) {
				instances_.push_back(MakeInstance(entry));
			}
		}
		ImGui::PopID();
		ImGui::Checkbox("Show Gizmo", &showGizmo_);
	}

	// ================- 保存 -================
	ImGui::SeparatorText("File");
	if (ImGui::Button("Save")) {
		Save();
	}
	ImGui::SameLine();
	if (ImGui::Button("Reload")) {
		std::vector<SpaceZoneLayoutFile::Entry> loaded;
		if (SpaceZoneLayoutFile::Load(loaded)) {
			loadedLayouts_ = std::move(loaded);
			ApplyLoadedLayouts();
			selected_ = -1;
		}
	}
	const size_t unusedCount = CollectUnusedLayouts().size();
	if (unusedCount > 0) {
		ImGui::Text("Unused layouts in file: %u", static_cast<uint32_t>(unusedCount));
		ImGui::Checkbox("Keep Unused Layouts On Save", &keepUnusedLayouts_);
		ImGui::SetItemTooltip("Layouts of zones that are no longer added in code");
	}

	if (ImGui::CollapsingHeader("Visual")) {
		renderer_.DrawImGui();
	}
#endif
}

void SpaceZoneManager::DrawGizmo([[maybe_unused]] const Camera* camera) {
#ifdef USE_IMGUI
	if (!showGizmo_ || !camera || selected_ < 0 || selected_ >= static_cast<int>(entries_.size())) {
		return;
	}
	Entry* entry = entries_[selected_].get();

	float view[16];
	float projection[16];
	float world[16];
	const Matrix4x4 viewMatrix = camera->GetViewMatrix();
	const Matrix4x4 projectionMatrix = camera->GetProjectionMatrix();
	const Matrix4x4 worldMatrix = Matrix::MakeTranslationMatrix(entry->layout.position);
	std::memcpy(view, viewMatrix.m, sizeof(view));
	std::memcpy(projection, projectionMatrix.m, sizeof(projection));
	std::memcpy(world, worldMatrix.m, sizeof(world));

	ImGuizmo::PushID("SpaceZoneManager");
	ImGuizmo::Enable(true);
	const bool changed = ImGuizmo::Manipulate(view, projection, ImGuizmo::TRANSLATE, ImGuizmo::WORLD, world);
	ImGuizmo::PopID();

	if (changed) {
		entry->layout.position = { world[12], world[13], world[14] };
		entry->layout.Validate(entry->defaultLayout);
	}
#endif
}

void SpaceZoneManager::Save() const {
	std::vector<SpaceZoneLayoutFile::Entry> entries;
	entries.reserve(entries_.size() + loadedLayouts_.size());
	for (const auto& entry : entries_) {
		entries.push_back({ entry->name, entry->layout });
	}
	if (keepUnusedLayouts_) {
		for (auto& unused : CollectUnusedLayouts()) {
			entries.push_back(std::move(unused));
		}
	}
	SpaceZoneLayoutFile::Save(entries);
	renderer_.SaveConfig();
}

bool SpaceZoneManager::TakesPlayerControl() const {
	return running_ && running_->event && running_->event->TakesPlayerControl();
}

bool SpaceZoneManager::DestroyZone(const std::string& name) {
	Instance* instance = FindInstance(FindEntry(name));
	if (!instance) {
		return false;
	}
	instance->destroyRequested = true;
	return true;
}

void SpaceZoneManager::RespawnAll() {
	for (auto& entry : entries_) {
		if (!FindInstance(entry.get())) {
			instances_.push_back(MakeInstance(entry.get()));
		}
	}
}

// ================================================================
// private
// ================================================================

void SpaceZoneManager::Start(Instance& instance) {
	std::unique_ptr<IZoneEvent> event = instance.entry->creator();
	if (!event) {
		return;
	}

	instance.context = baseContext_;
	instance.context.zoneName = &instance.entry->name;
	instance.context.layout = &instance.entry->layout;
	Instance* self = &instance;
	instance.context.requestDestroy = [self]() { self->destroyRequested = true; };

	instance.event = std::move(event);
	instance.state = ZoneState::Running;
	running_ = &instance;
	instance.event->Initialize(instance.context);
}

void SpaceZoneManager::Finish(Instance& instance) {
	instance.event.reset();
	instance.state = ZoneState::Cooldown;
	instance.cooldownTimer = instance.entry->layout.cooldown;
	if (running_ == &instance) {
		running_ = nullptr;
	}
}

void SpaceZoneManager::FlushDestroyed() {
	for (auto it = instances_.begin(); it != instances_.end();) {
		Instance* instance = it->get();
		if (!instance->destroyRequested) {
			++it;
			continue;
		}
		if (running_ == instance) {
			running_ = nullptr;
		}
		if (candidate_ == instance) {
			candidate_ = nullptr;
		}
		// イベントのデストラクタはここで走る
		it = instances_.erase(it);
	}
}

void SpaceZoneManager::UpdateRenderer() {
	renderer_.Begin();

	// ガイド線: 並び順にインスタンスが残っているゾーンの中心をつなぐ
	const Vector3* previous = nullptr;
	Vector3 previousCenter{};
	for (const auto& entry : entries_) {
		if (!FindInstance(entry.get())) {
			continue;
		}
		const Vector3 center = entry->layout.GetCenter();
		if (previous) {
			renderer_.AddGuide(previousCenter, center);
		}
		previousCenter = center;
		previous = &previousCenter;
	}

	// 円柱: クールダウン中は描かない
	for (const auto& instance : instances_) {
		switch (instance->state) {
		case ZoneState::Idle:
			renderer_.AddZone(instance->entry->layout,
				instance.get() == candidate_ ? SpaceZoneRenderer::ZoneLook::Candidate : SpaceZoneRenderer::ZoneLook::Idle);
			break;
		case ZoneState::Running:
			renderer_.AddZone(instance->entry->layout, SpaceZoneRenderer::ZoneLook::Running);
			break;
		default:
			break;
		}
	}

	renderer_.End();
}

SpaceZoneManager::Instance* SpaceZoneManager::FindInstance(const Entry* entry) const {
	if (!entry) {
		return nullptr;
	}
	for (const auto& instance : instances_) {
		if (instance->entry == entry) {
			return instance.get();
		}
	}
	return nullptr;
}

SpaceZoneManager::Entry* SpaceZoneManager::FindEntry(const std::string& name) const {
	for (const auto& entry : entries_) {
		if (entry->name == name) {
			return entry.get();
		}
	}
	return nullptr;
}

std::unique_ptr<SpaceZoneManager::Instance> SpaceZoneManager::MakeInstance(Entry* entry) const {
	auto instance = std::make_unique<Instance>();
	instance->entry = entry;
	return instance;
}

void SpaceZoneManager::ApplyLoadedLayouts() {
	for (auto& entry : entries_) {
		entry->layout = entry->defaultLayout;
		for (const auto& loaded : loadedLayouts_) {
			if (loaded.name == entry->name) {
				entry->layout = loaded.layout;
				entry->layout.Validate(entry->defaultLayout);
				break;
			}
		}
	}
	SortEntriesByFileOrder();
}

void SpaceZoneManager::SortEntriesByFileOrder() {
	// ファイルにあるものはファイルの順、無いものはその後ろに登録順
	auto key = [this](const Entry& entry) -> uint64_t {
		for (size_t i = 0; i < loadedLayouts_.size(); ++i) {
			if (loadedLayouts_[i].name == entry.name) {
				return i;
			}
		}
		return static_cast<uint64_t>(loadedLayouts_.size()) + entry.registrationOrder;
	};
	std::stable_sort(entries_.begin(), entries_.end(),
		[&](const std::unique_ptr<Entry>& a, const std::unique_ptr<Entry>& b) { return key(*a) < key(*b); });
}

void SpaceZoneManager::SortEntriesByDistance() {
	auto distance = [this](const Entry& entry) {
		const float dx = entry.layout.position.x - origin_.x;
		const float dz = entry.layout.position.z - origin_.z;
		return dx * dx + dz * dz;
	};
	std::stable_sort(entries_.begin(), entries_.end(),
		[&](const std::unique_ptr<Entry>& a, const std::unique_ptr<Entry>& b) { return distance(*a) < distance(*b); });
}

std::vector<SpaceZoneLayoutFile::Entry> SpaceZoneManager::CollectUnusedLayouts() const {
	std::vector<SpaceZoneLayoutFile::Entry> unused;
	for (const auto& loaded : loadedLayouts_) {
		if (!FindEntry(loaded.name)) {
			unused.push_back(loaded);
		}
	}
	return unused;
}

const char* SpaceZoneManager::ToString(ZoneState state) {
	switch (state) {
	case ZoneState::Idle:
		return "Idle";
	case ZoneState::Running:
		return "Running";
	case ZoneState::Cooldown:
		return "Cooldown";
	}
	return "?";
}
