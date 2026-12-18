#include "ArgumentNode.h"
#include <Compute/Graph/ComputeGraph.h>
#include <Compute/Graph/ComputeGraphEditorUtil.h>
#include <Tool/Binary/BinaryManager.h>
#include <format>

#ifdef USE_IMGUI
#include <imgui/imgui.h>
#endif

using namespace SHEngine;

GPUBuffer* ArgumentNode::ResolveSource(const ComputeArguments& arguments) {
	auto it = arguments.buffers.find(argumentName);
	return it != arguments.buffers.end() ? it->second : nullptr;
}

GPUBuffer* ArgumentNode::PreviewSource([[maybe_unused]] ComputeGraph& graph) {
#ifdef USE_IMGUI
	return GraphEditor::FindBoundArgument(graph.GetName(), argumentName);
#else
	return nullptr;
#endif
}

std::string ArgumentNode::DescribeMissingSource() const {
	return std::format("引数 \"{}\" がBindされていません", argumentName);
}

void ArgumentNode::Save(BinaryManager& bin) const {
	bin.Register(argumentName);
}

void ArgumentNode::Load(BinaryManager& bin) {
	bin.Reverse(argumentName);
}

void ArgumentNode::BuildView(GraphNodeView& view, ComputeGraph& graph) {
	view.title = "Argument";
	view.headerColor = GraphColor(120, 90, 40);
	GPUBuffer* buffer = PreviewSource(graph);
	int row = view.AddRow(argumentName.empty() ? "(名前未設定)" : argumentName);
	view.AddOutputPin(row, buffer ? GraphNodeView::kOutputColor : GraphNodeView::kUnknownColor);
#ifdef USE_IMGUI
	view.AddRow(buffer ? GraphEditor::BufferTypeText(buffer) : "(Bindされていません)", GraphNodeView::kDimTextColor);
#endif
}

void ArgumentNode::DrawProperties([[maybe_unused]] ComputeGraph& graph) {
#ifdef USE_IMGUI
	using namespace GraphEditor;
	ImGui::TextDisabled("Argument");
	if (InputString("名前", argumentName)) graph.MarkEdited();
	GPUBuffer* buffer = PreviewSource(graph);
	ImGui::Text("%s", buffer ? BufferTypeText(buffer).c_str() : "Bindされていません");

	std::set<std::string> names = BoundArgumentNames(graph.GetName());
	if (!names.empty()) {
		ImGui::TextDisabled("コードでBindされている名前");
		if (NameButtons(names, argumentName)) graph.MarkEdited();
	}
#endif
}
