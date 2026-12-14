#include "LoopNode.h"
#include <Compute/Graph/ComputeGraph.h>
#include <Compute/Graph/ComputeGraphEditorUtil.h>
#include <Tool/Binary/BinaryManager.h>
#include <algorithm>
#include <format>

#ifdef USE_IMGUI
#include <imgui/imgui.h>
#endif

using namespace SHEngine;

namespace {
	constexpr uint32_t kLoopHeaderColor = GraphColor(120, 70, 140);
}

// ============================================================
// LoopBegin
// ============================================================

bool LoopBeginNode::ResolveCount(const ComputeArguments& arguments, uint32_t& outCount) const {
	if (countArgument.empty()) {
		outCount = count;
		return true;
	}
	if (const uint32_t* found = arguments.FindCount(countArgument)) {
		outCount = *found;
		return true;
	}
	outCount = 0;
	return false;
}

void LoopBeginNode::Execute(GraphExecution& execution) {
	remaining_ = 0;
	const size_t end = execution.GetMatchIndex(execution.GetCurrentIndex());
	if (end == GraphExecution::npos) {
		execution.SetStatus(*this, "対応するLoopEndがありません (後ろは1回だけ実行します)");
		return;
	}

	uint32_t loopCount = 0;
	std::string status;
	if (!ResolveCount(execution.GetArguments(), loopCount)) {
		status = std::format("数 \"{}\" がSetCountされていません", countArgument);
	} else if (loopCount > kMaxCount) {
		status = std::format("回数が上限({})を超えたため切り詰めました ({})", kMaxCount, loopCount);
		loopCount = kMaxCount;
	}
	execution.SetStatus(*this, status);

	if (loopCount == 0) {
		// 中身を飛ばして、LoopEndの次へ
		execution.JumpTo(end + 1);
		return;
	}
	remaining_ = loopCount;
	execution.MarkExecuted(*this);
}

bool LoopBeginNode::NextIteration() {
	if (remaining_ > 1) {
		--remaining_;
		return true;
	}
	remaining_ = 0;
	return false;
}

void LoopBeginNode::Save(BinaryManager& bin) const {
	bin.Register(count);
	bin.Register(countArgument);
}

void LoopBeginNode::Load(BinaryManager& bin) {
	bin.Reverse(count);
	bin.Reverse(countArgument);
}

void LoopBeginNode::BuildView(GraphNodeView& view, [[maybe_unused]] ComputeGraph& graph) {
	view.title = "Loop";
	view.headerColor = kLoopHeaderColor;
	view.AddExecInput();
	view.AddExecOutput();
	if (countArgument.empty()) {
		view.AddRow(std::format("x {}", count));
	} else {
		std::string text = std::format("x 引数 \"{}\"", countArgument);
#ifdef USE_IMGUI
		if (const ComputeArguments* arguments = GraphEditor::PreviewArguments(graph.GetName())) {
			if (const uint32_t* found = arguments->FindCount(countArgument)) {
				text += std::format(" = {}", *found);
			}
		}
#endif
		view.AddRow(text);
	}
	if (!status_.empty()) {
		view.AddRow(status_, GraphNodeView::kErrorColor);
	}
}

void LoopBeginNode::DrawProperties([[maybe_unused]] ComputeGraph& graph) {
#ifdef USE_IMGUI
	using namespace GraphEditor;
	ImGui::TextDisabled("Loop");
	ImGui::TextWrapped("対応するLoopEndまでを指定回数くり返します");

	bool useArgument = !countArgument.empty();
	if (ImGui::Checkbox("回数を引数(SetCount)から取る", &useArgument)) {
		if (useArgument) {
			std::set<std::string> names = BoundCountNames(graph.GetName());
			countArgument = names.empty() ? "Count" : *names.begin();
		} else {
			countArgument.clear();
		}
		graph.MarkEdited();
	}
	if (useArgument) {
		if (InputString("数の名前", countArgument)) graph.MarkEdited();
		if (NameButtons(BoundCountNames(graph.GetName()), countArgument)) graph.MarkEdited();
	} else {
		uint32_t value = count;
		if (ImGui::InputScalar("回数", ImGuiDataType_U32, &value)) {
			count = std::min(value, kMaxCount);
			graph.MarkEdited();
		}
	}

	if (!status_.empty()) {
		ImGui::TextColored(ImVec4(1.0f, 0.4f, 0.4f, 1.0f), "%s", status_.c_str());
	} else if (lastExecuteFrame_ != UINT32_MAX) {
		ImGui::TextDisabled("最終実行: frame %u", lastExecuteFrame_);
	}
#endif
}

// ============================================================
// LoopEnd
// ============================================================

void LoopEndNode::Execute(GraphExecution& execution) {
	const size_t begin = execution.GetMatchIndex(execution.GetCurrentIndex());
	LoopBeginNode* loop = dynamic_cast<LoopBeginNode*>(execution.GetNodeAt(begin));
	if (!loop) {
		execution.SetStatus(*this, "対応するLoopBeginがありません");
		return;
	}
	execution.SetStatus(*this, "");
	execution.MarkExecuted(*this);
	if (loop->NextIteration()) {
		execution.JumpTo(begin + 1);
	}
}

void LoopEndNode::BuildView(GraphNodeView& view, ComputeGraph& /*graph*/) {
	view.title = "LoopEnd";
	view.headerColor = kLoopHeaderColor;
	view.AddExecInput();
	view.AddExecOutput();
	if (!status_.empty()) {
		view.AddRow(status_, GraphNodeView::kErrorColor);
	}
}

void LoopEndNode::DrawProperties([[maybe_unused]] ComputeGraph& graph) {
#ifdef USE_IMGUI
	ImGui::TextDisabled("LoopEnd");
	ImGui::TextWrapped("対応するLoopの次へ戻ります。回数はLoop側で設定します");
	if (!status_.empty()) {
		ImGui::TextColored(ImVec4(1.0f, 0.4f, 0.4f, 1.0f), "%s", status_.c_str());
	}
#endif
}
