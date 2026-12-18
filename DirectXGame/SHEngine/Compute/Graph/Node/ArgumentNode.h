#pragma once
#include <Compute/Graph/Node/GraphNode.h>

namespace SHEngine {

	// @brief コードからComputeTrigger::Bindで渡されるバッファを出すノード
	class ArgumentNode : public GraphNode {
	public:

		static constexpr std::string_view kTypeName = "Argument";

		std::string_view GetTypeName() const override { return kTypeName; }
		bool HasResourceOutput() const override { return true; }

		GPUBuffer* ResolveSource(const ComputeArguments& arguments) override;
		GPUBuffer* PreviewSource(ComputeGraph& graph) override;
		std::string DescribeMissingSource() const override;

		void Save(BinaryManager& bin) const override;
		void Load(BinaryManager& bin) override;

		void BuildView(GraphNodeView& view, ComputeGraph& graph) override;
		void DrawProperties(ComputeGraph& graph) override;

		// ---- 設定 (保存する) ----
		std::string argumentName;
	};

}
