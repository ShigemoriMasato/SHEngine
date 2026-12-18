#pragma once
#include <Compute/Graph/Node/GraphNode.h>

namespace SHEngine {

	// @brief ResourceRegistryに登録されたバッファ・テクスチャを出すノード
	class ResourceNode : public GraphNode {
	public:

		static constexpr std::string_view kTypeName = "Resource";

		std::string_view GetTypeName() const override { return kTypeName; }
		bool HasResourceOutput() const override { return true; }

		GPUBuffer* ResolveSource(const ComputeArguments& arguments) override;
		std::string DescribeMissingSource() const override;

		void Save(BinaryManager& bin) const override;
		void Load(BinaryManager& bin) override;

		void BuildView(GraphNodeView& view, ComputeGraph& graph) override;
		void DrawProperties(ComputeGraph& graph) override;

		// @brief 指すリソースを設定する
		void SetResource(const ResourceRef& ref);
		// @brief 読み込み直後など、IDではなく名前で探し直すようにする
		void SetResourceName(ResourceRef::Source source, const std::string& name);
		const std::string& GetResourceName() const { return resourceName_; }

	private:

		ResourceRef resource_;
		std::string resourceName_;					// 保存用の名前 (ResourceRegistry::GetPersistentName)
		uint32_t resolveGeneration_ = UINT32_MAX;	// 名前から再検索したときのResourceRegistryの世代
	};

}
