#include "ResourceNode.h"
#include <Compute/Graph/ComputeGraph.h>
#include <Compute/Graph/ComputeGraphEditorUtil.h>
#include <Tool/Binary/BinaryManager.h>
#include <format>

#ifdef USE_IMGUI
#include <imgui/imgui.h>
#endif

using namespace SHEngine;

void ResourceNode::SetResource(const ResourceRef& ref) {
	resource_ = ref;
	resourceName_ = ResourceRegistry::GetPersistentName(ref);
	resolveGeneration_ = UINT32_MAX;
}

void ResourceNode::SetResourceName(ResourceRef::Source source, const std::string& name) {
	// IDは起動ごとに変わるので、名前で探し直す
	resource_ = {};
	resource_.source = source;
	resource_.id = -1;
	resourceName_ = name;
	resolveGeneration_ = UINT32_MAX;
}

GPUBuffer* ResourceNode::ResolveSource(const ComputeArguments& /*arguments*/) {
	GPUBuffer* buffer = ResourceRegistry::Resolve(resource_);
	if (buffer) {
		return buffer;
	}
	// 削除された・まだ作られていない・読み込んだ直後でIDがない → 名前で探し直す(リソースが増減したときだけ)
	const uint32_t generation = ResourceRegistry::GetGeneration();
	if (resolveGeneration_ != generation && !resourceName_.empty()) {
		resolveGeneration_ = generation;
		ResourceRef found = ResourceRegistry::FindByPersistentName(resource_.source, resourceName_);
		if (!found.IsNone()) {
			resource_ = found;
			buffer = ResourceRegistry::Resolve(found);
		}
	}
	return buffer;
}

std::string ResourceNode::DescribeMissingSource() const {
	return std::format("リソース \"{}\" が見つかりません", resourceName_);
}

void ResourceNode::Save(BinaryManager& bin) const {
	// 名前が変わっていても今の名前で保存する
	std::string current = ResourceRegistry::GetPersistentName(resource_);
	bin.Register(uint8_t(resource_.source));
	bin.Register(current.empty() ? resourceName_ : current);
}

void ResourceNode::Load(BinaryManager& bin) {
	uint8_t source = 0;
	std::string name;
	bin.Reverse(source);
	bin.Reverse(name);
	SetResourceName(ResourceRef::Source(source), name);
}

void ResourceNode::BuildView(GraphNodeView& view, ComputeGraph& graph) {
	view.title = "Resource";
	view.headerColor = GraphColor(60, 110, 70);
#ifdef USE_IMGUI
	using namespace GraphEditor;
	GPUBuffer* buffer = PreviewSource(graph);
	int row = view.AddRow(resourceName_.empty() ? "(未設定)" : resourceName_, buffer ? GraphNodeView::kTextColor : GraphNodeView::kErrorColor);
	view.AddOutputPin(row, buffer && buffer->IsTexture() ? PinColor(SlotRequest::Type::Texture) : GraphNodeView::kOutputColor);
	view.AddRow(buffer ? BufferTypeText(buffer) : "(見つかりません)", GraphNodeView::kDimTextColor);
#else
	(void)graph;
#endif
}

void ResourceNode::DrawProperties([[maybe_unused]] ComputeGraph& graph) {
#ifdef USE_IMGUI
	using namespace GraphEditor;
	GPUBuffer* buffer = PreviewSource(graph);
	ImGui::TextDisabled("Resource");
	ImGui::TextWrapped("%s", resourceName_.empty() ? "(未設定)" : resourceName_.c_str());
	ImGui::Text("%s", buffer ? BufferTypeText(buffer).c_str() : "見つかりません");

	// つながっているピンの条件で選び直す
	const GraphPin* pin = nullptr;
	for (const auto& link : graph.GetLinks()) {
		if (link.from != id_) continue;
		if (const GraphNode* target = graph.GetNode(link.to)) pin = ComputeGraph::FindPin(*target, link.pin);
		break;
	}
	ImGui::BeginDisabled(pin == nullptr);
	if (ImGui::Button("Resourceウィンドウで選び直す")) {
		std::string graphName = graph.GetName();
		GraphNodeID id = id_;
		ResourceRegistry::BeginSelection(pin->request, [graphName, id](const ResourceRef& ref) {
			ComputeGraph* target = ComputeGraphRegistry::Find(graphName);
			ResourceNode* node = target ? target->GetNodeAs<ResourceNode>(id) : nullptr;
			if (!node) return;
			node->SetResource(ref);
			target->MarkEdited();
			});
	}
	ImGui::EndDisabled();
	if (!pin) {
		ImGui::TextDisabled("(ピンにつなぐと選び直せます)");
	}
#endif
}
