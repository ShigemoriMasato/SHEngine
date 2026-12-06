#include "ImGuiWindowManager.h"
#include <imgui/imgui.h>
#include <nlohmann/json.hpp>
#include <filesystem>
#include <fstream>

ImGuiWindowManager::ImGuiWindowManager() {
	LoadOpenStates();
}

ImGuiWindowManager::~ImGuiWindowManager() {
	if (isOpenStateDirty_) {
		SaveOpenStates();
	}
}

void ImGuiWindowManager::LoadOpenStates() {
#ifdef USE_IMGUI
	std::ifstream file(kSaveFilePath);
	if (!file.is_open()) {
		return;
	}
	nlohmann::json json = nlohmann::json::parse(file, nullptr, false);
	if (!json.is_object()) {
		return;
	}
	for (auto& [key, value] : json.items()) {
		if (value.is_boolean()) {
			savedOpenStates_[key] = value.get<bool>();
		}
	}
#endif
}

void ImGuiWindowManager::SaveOpenStates() {
#ifdef USE_IMGUI
	std::error_code ec;
	std::filesystem::create_directories(kSaveDirectory, ec);
	std::ofstream file(kSaveFilePath);
	if (!file.is_open()) {
		return;
	}
	nlohmann::json json = nlohmann::json::object();
	for (const auto& [key, isOpen] : savedOpenStates_) {
		json[key] = isOpen;
	}
	file << json.dump(4);
	isOpenStateDirty_ = false;
#endif
}

void ImGuiWindowManager::RecordOpenState(const std::string& key, bool isOpen) {
	auto [it, inserted] = savedOpenStates_.try_emplace(key, isOpen);
	if (inserted || it->second != isOpen) {
		it->second = isOpen;
		isOpenStateDirty_ = true;
	}
}

void ImGuiWindowManager::PushGroup(const std::string& groupName) {
	groupStack_.push_back(groupName);
}

void ImGuiWindowManager::PopGroup() {
	if (!groupStack_.empty()) {
		groupStack_.pop_back();
	}
}

std::string ImGuiWindowManager::Add(std::function<void()> drawImGui, const std::string& name, std::string group) {
	std::string factGroup;
	for (const auto& g : groupStack_) {
		factGroup += g + "/";
	}
	factGroup += group;

	// 前回開いていたウィンドウは開いた状態で始める
	auto initialOpen = [&](const std::string& key) {
		auto it = savedOpenStates_.find(key);
		return it != savedOpenStates_.end() && it->second;
		};

	if(factGroup.empty()) {
		confTree_.emplace(name, Branch{ Conf{initialOpen(name)}, {} });
		drawImGuiList_[name] = drawImGui;
		return name;
	}

	if (factGroup[factGroup.size() - 1] != '/') {
		factGroup += '/';
	}

	size_t pos = factGroup.find('/');
	size_t prevPos = 0;
	auto branch = &confTree_;
	while (pos != std::string::npos) {
		std::string parentName = factGroup.substr(prevPos, pos - prevPos);
		branch = &(*branch)[parentName].children;
		prevPos = pos + 1;
		pos = factGroup.find('/', pos + 1);
	}

	// 既に登録されている場合は何もしない
	if (branch->contains(name)) {
		return factGroup + name;
	}

	branch->emplace(name, Branch{ Conf{initialOpen(factGroup + name)}, {} });

	drawImGuiList_[factGroup + name] = drawImGui;
	return factGroup + name;
}

void ImGuiWindowManager::Remove(const std::string& key) {
	if (isDrawing_) {
		pendingRemoves_.push_back(key);
		return;
	}
	RemoveImmediate(key);
}

void ImGuiWindowManager::RemoveImmediate(const std::string& key) {
	if (drawImGuiList_.erase(key) == 0) {
		return;
	}

	// キーを '/' で分割し、根から葉までの (所属マップ, 名前) を辿る
	std::vector<std::pair<std::unordered_map<std::string, Branch>*, std::string>> path;
	auto* branch = &confTree_;
	size_t prevPos = 0;
	size_t pos = key.find('/');
	while (true) {
		std::string segment = key.substr(prevPos, pos == std::string::npos ? std::string::npos : pos - prevPos);
		auto it = branch->find(segment);
		if (it == branch->end()) {
			return;
		}
		path.emplace_back(branch, segment);
		if (pos == std::string::npos) {
			break;
		}
		branch = &it->second.children;
		prevPos = pos + 1;
		pos = key.find('/', prevPos);
	}

	// 葉から根へ、子を持たなくなったノードを消す
	// (子が空のノードは DrawImGui でボタンとして表示されてしまうため、空のグループも残さない)
	for (auto it = path.rbegin(); it != path.rend(); ++it) {
		auto& [map, name] = *it;
		auto found = map->find(name);
		if (found == map->end() || !found->second.children.empty()) {
			break;
		}
		map->erase(found);
	}
}

void ImGuiWindowManager::DrawImGui() {
#ifdef USE_IMGUI

	isDrawing_ = true;

	//子供がいたらドロップダウン、いなければボタンを表示する
	auto drawBranch = [&](auto&& self, std::unordered_map<std::string, Branch>& branch) -> void {
		for (auto& [name, childBranch] : branch) {
			if (childBranch.children.empty()) {
				if (ImGui::Button(name.c_str())) {
					childBranch.conf.isOpen = true;
				}
				if (childBranch.conf.isOpen) {
					ImGui::SameLine();
					ImGui::PushID(name.c_str());
					if (ImGui::Button("X")) {
						childBranch.conf.isOpen = false;
					}
					ImGui::PopID();
				}
			} else {
				if (ImGui::TreeNode(name.c_str())) {                                                           
					self(self, childBranch.children);
					ImGui::TreePop();
				}
			}
		}
		};

	ImGui::Begin("Configure");

	drawBranch(drawBranch, confTree_);

	ImGui::End();

	size_t pos = 0;
	size_t prevPos = 0;
	for (auto& [name, drawImGui] : drawImGuiList_) {
		pos = name.find('/');
		prevPos = 0;
		auto* branch = &confTree_;
		while (pos != std::string::npos) {
			branch = &(*branch)[name.substr(prevPos, pos - prevPos)].children;
			prevPos = pos + 1;
			pos = name.find('/', pos + 1);
		}
		std::string leafName = name.substr(prevPos);
		bool& isOpen = (*branch)[leafName].conf.isOpen;

		if (isOpen) {
			ImGui::Begin(name.c_str(), &isOpen);
			drawImGui();
			ImGui::End();
		}

		// ボタン / X / ウィンドウの閉じるボタンによる開閉変化を記録
		RecordOpenState(name, isOpen);
	}

	isDrawing_ = false;
	for (const auto& key : pendingRemoves_) {
		RemoveImmediate(key);
	}
	pendingRemoves_.clear();

	// 開閉状態が変わったら保存(登録されていないキーの記録も保持したまま書き出す)
	if (isOpenStateDirty_) {
		SaveOpenStates();
	}

#endif
}
