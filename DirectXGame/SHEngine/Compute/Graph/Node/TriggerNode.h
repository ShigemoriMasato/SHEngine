#pragma once
#include <Compute/Graph/Node/GraphNode.h>

namespace SHEngine {

	// @brief 実行の起点。グラフに1つ。コードのComputeTriggerと対応する
	class TriggerNode : public GraphNode {
	public:

		static constexpr std::string_view kTypeName = "Trigger";

		std::string_view GetTypeName() const override { return kTypeName; }
		bool HasExecOutput() const override { return true; }
		bool CanDelete() const override { return false; }

		void BuildView(GraphNodeView& view, ComputeGraph& graph) override;
		void DrawProperties(ComputeGraph& graph) override;
	};

}
