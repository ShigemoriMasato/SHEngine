#include "GpuProfiler.h"
#include <algorithm>
#include <format>

#ifdef USE_IMGUI
#include <imgui/imgui.h>
#endif

namespace {

	// 移動平均に新しい値を混ぜる割合。小さいほど値が落ち着き、変化への追従は遅くなる
	constexpr double kAverageRate = 0.05;

	void UpdateAverage(double& average, double value) {
		average += (value - average) * kAverageRate;
	}

#ifdef USE_IMGUI
	/// @brief 割合バーの色を、負荷の大きさから決める
	/// @param milliseconds この項目の平均時間
	/// @param ratio 計測した全項目の合計に対する割合 (0~1)
	ImVec4 GetLoadColor([[maybe_unused]] double milliseconds, [[maybe_unused]] double ratio) {
		// TODO(human)
		return ImGui::GetStyleColorVec4(ImGuiCol_PlotHistogram);
	}
#endif

}

void GpuProfiler::Collect(const SHEngine::ICommandContext* compute, const SHEngine::ICommandContext* direct) {
	const auto& computeResults = compute->GetTimeStampResults();
	const auto& directResults = direct->GetTimeStampResults();
	if (computeResults.empty() && directResults.empty()) {
		// 起動直後でまだ届いていない。0として平均に混ぜない
		return;
	}

	BeginNode(root_);
	AddResults(computeResults, kCompute);
	AddResults(directResults, kDraw);
	FinishNode(root_);
}

void GpuProfiler::Reset() {
	root_ = Node{};
	frameAverage_ = {};
}

void GpuProfiler::AddResults(const std::vector<SHEngine::GPUTimeResult>& results, Queue queue) {
	// 親は必ず子より前に並んでいるので、前から順にパスを組み立てられる
	std::vector<std::string> paths(results.size());
	for (size_t i = 0; i < results.size(); ++i) {
		const SHEngine::GPUTimeResult& result = results[i];
		const double milliseconds = result.seconds * 1000.0;

		if (result.parent < 0) {
			// フレーム全体。待ち時間を含むので、ツリーには入れない
			UpdateAverage(frameAverage_[queue], milliseconds);
			continue;
		}

		const std::string& parentPath = paths[result.parent];
		paths[i] = parentPath.empty() ? result.name : parentPath + "/" + result.name;

		// 同じ名前が1フレームに何度もあれば合計する
		Node& node = FindOrCreate(paths[i]);
		node.current[queue] += milliseconds;
		node.isMeasured[queue] = true;
	}
}

GpuProfiler::Node& GpuProfiler::FindOrCreate(const std::string& path) {
	Node* node = &root_;
	size_t begin = 0;
	while (begin <= path.size()) {
		const size_t end = std::min(path.find('/', begin), path.size());
		const std::string segment = path.substr(begin, end - begin);
		begin = end + 1;

		// "名前#ID" は "名前" の下に "#ID" として入れ、同名のものを合計できるようにする
		const size_t idPos = segment.rfind('#');
		if (idPos != std::string::npos && idPos > 0) {
			node = &node->children[segment.substr(0, idPos)];
			node = &node->children[segment.substr(idPos)];
		} else {
			node = &node->children[segment];
		}
	}
	return *node;
}

void GpuProfiler::BeginNode(Node& node) {
	node.current = {};
	node.isMeasured = {};
	for (auto& [name, child] : node.children) {
		BeginNode(child);
	}
}

void GpuProfiler::FinishNode(Node& node) {
	std::array<double, kQueueCount> childTotal{};
	for (auto& [name, child] : node.children) {
		FinishNode(child);
		for (int i = 0; i < kQueueCount; ++i) {
			childTotal[i] += child.current[i];
		}
	}

	for (int i = 0; i < kQueueCount; ++i) {
		// 自身が計測されていれば、その時間に子の分も含まれている
		if (!node.isMeasured[i]) {
			node.current[i] = childTotal[i];
		}
		UpdateAverage(node.average[i], node.current[i]);
	}
	node.peak = std::max(node.peak, node.current[kCompute] + node.current[kDraw]);
}

void GpuProfiler::DrawImGui() {
#ifdef USE_IMGUI
	const double total = root_.GetAverageTotal();

	ImGui::Text("計測した処理の合計: %.3f ms  (Compute %.3f / 描画 %.3f)",
		total, root_.average[kCompute], root_.average[kDraw]);
	ImGui::TextDisabled("フレーム全体(待ち時間を含む): Compute %.3f ms / Direct %.3f ms",
		frameAverage_[kCompute], frameAverage_[kDraw]);

	ImGui::Checkbox("重い順", &sortByTime_);
	ImGui::SameLine();
	if (ImGui::Button("リセット")) {
		Reset();
	}

	constexpr ImGuiTableFlags kTableFlags = ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerV |
		ImGuiTableFlags_Resizable | ImGuiTableFlags_ScrollY;
	if (ImGui::BeginTable("GpuProfiler", 6, kTableFlags)) {
		ImGui::TableSetupScrollFreeze(0, 1);
		ImGui::TableSetupColumn("区間 / 処理", ImGuiTableColumnFlags_WidthStretch, 3.0f);
		ImGui::TableSetupColumn("合計 ms", ImGuiTableColumnFlags_WidthFixed, 70.0f);
		ImGui::TableSetupColumn("Compute", ImGuiTableColumnFlags_WidthFixed, 70.0f);
		ImGui::TableSetupColumn("描画", ImGuiTableColumnFlags_WidthFixed, 70.0f);
		ImGui::TableSetupColumn("最大 ms", ImGuiTableColumnFlags_WidthFixed, 70.0f);
		ImGui::TableSetupColumn("割合", ImGuiTableColumnFlags_WidthStretch, 2.0f);
		ImGui::TableHeadersRow();

		// リセット直後など、まだ何もなければ見出しだけになる
		DrawNode("", root_, total);

		ImGui::EndTable();
	}
#endif
}

void GpuProfiler::DrawNode([[maybe_unused]] const std::string& name, [[maybe_unused]] const Node& node, [[maybe_unused]] double total) const {
#ifdef USE_IMGUI
	const bool isRoot = &node == &root_;

	const Node* shown = &node;
	std::string label = name;
	if (!isRoot && !node.children.empty() && node.children.begin()->first.starts_with('#')) {
		if (node.children.size() == 1) {
			// 同名のものが他になければ、"#ID" の段を省く
			shown = &node.children.begin()->second;
		} else {
			label = std::format("{} x{}", name, node.children.size());
		}
	}

	bool isOpen = true;
	if (!isRoot) {
		ImGui::TableNextRow();
		ImGui::TableNextColumn();
		ImGuiTreeNodeFlags flags = ImGuiTreeNodeFlags_SpanAllColumns;
		if (shown->children.empty()) {
			flags |= ImGuiTreeNodeFlags_Leaf | ImGuiTreeNodeFlags_Bullet;
		}
		// 個数が変わっても開閉状態が保たれるよう、IDには元の名前を使う
		isOpen = ImGui::TreeNodeEx(name.c_str(), flags, "%s", label.c_str());

		const double average = node.GetAverageTotal();
		const double ratio = total > 0.0 ? average / total : 0.0;
		ImGui::TableNextColumn();
		ImGui::Text("%.3f", average);
		ImGui::TableNextColumn();
		ImGui::Text("%.3f", node.average[kCompute]);
		ImGui::TableNextColumn();
		ImGui::Text("%.3f", node.average[kDraw]);
		ImGui::TableNextColumn();
		ImGui::Text("%.3f", node.peak);
		ImGui::TableNextColumn();
		ImGui::PushStyleColor(ImGuiCol_PlotHistogram, GetLoadColor(average, ratio));
		ImGui::ProgressBar(float(ratio), ImVec2(-1.0f, ImGui::GetTextLineHeight()), std::format("{:.1f}%", ratio * 100.0).c_str());
		ImGui::PopStyleColor();
	}
	if (!isOpen) {
		return;
	}

	std::vector<const std::pair<const std::string, Node>*> children;
	for (const auto& child : shown->children) {
		children.push_back(&child);
	}
	if (sortByTime_) {
		std::stable_sort(children.begin(), children.end(), [](const auto* a, const auto* b) {
			return a->second.GetAverageTotal() > b->second.GetAverageTotal();
			});
	}
	for (const auto* child : children) {
		DrawNode(child->first, child->second, total);
	}

	if (!isRoot) {
		ImGui::TreePop();
	}
#endif
}
