#include "AreaGroupSelector.h"
#include <algorithm>
#include <imgui/imgui.h>

#ifdef USE_IMGUI
namespace {
	bool Contains(const std::vector<std::string>& names, const std::string& name) {
		return std::find(names.begin(), names.end(), name) != names.end();
	}
}
#endif

bool AreaGroupSelector::DrawImGui([[maybe_unused]] const char* label, [[maybe_unused]] const std::vector<std::string>& registered, [[maybe_unused]] const std::vector<std::string>& used) {
	bool changed = false;
#ifdef USE_IMGUI
	std::vector<std::string> options = registered;
	for (const std::string& name : used) {
		if (!Contains(options, name)) {
			options.push_back(name);
		}
	}

	// 最初の1回と、未登録のグループが使われなくなったとき
	if (!Contains(options, current_)) {
		const std::string next = options.empty() ? std::string() : options.front();
		changed = next != current_;
		current_ = next;
	}

	auto toLabel = [&](const std::string& name) {
		return Contains(registered, name) ? name : name + " (unregistered)";
	};
	if (ImGui::BeginCombo(label, options.empty() ? "-" : toLabel(current_).c_str())) {
		for (const std::string& name : options) {
			if (ImGui::Selectable(toLabel(name).c_str(), name == current_) && name != current_) {
				current_ = name;
				changed = true;
			}
		}
		ImGui::EndCombo();
	}
#endif
	return changed;
}

bool AreaGroupSelector::DrawMoveToImGui([[maybe_unused]] const char* label, [[maybe_unused]] const std::vector<std::string>& registered, [[maybe_unused]] std::string& group) {
	bool changed = false;
#ifdef USE_IMGUI
	if (ImGui::BeginCombo(label, group.c_str())) {
		for (const std::string& name : registered) {
			if (ImGui::Selectable(name.c_str(), name == group) && name != group) {
				group = name;
				current_ = name;
				changed = true;
			}
		}
		ImGui::EndCombo();
	}
#endif
	return changed;
}
