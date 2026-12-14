#include "TriggerNode.h"
#include <Compute/Graph/ComputeGraph.h>

#ifdef USE_IMGUI
#include <imgui/imgui.h>
#endif

using namespace SHEngine;

void TriggerNode::BuildView(GraphNodeView& view, ComputeGraph& graph) {
	view.title = "Trigger";
	view.headerColor = GraphColor(150, 60, 60);
	view.AddRow(graph.GetName());
	view.AddExecOutput();
}

void TriggerNode::DrawProperties([[maybe_unused]] ComputeGraph& graph) {
#ifdef USE_IMGUI
	ImGui::TextDisabled("Trigger");
	ImGui::TextWrapped("%s", graph.GetName().c_str());
	ImGui::TextDisabled("コードからFireすると、ここから\n実行順にたどってDispatchします");
#endif
}
