#pragma once
#include <Compute/Graph/Node/GraphNode.h>
#include <Compute/ComputeObject.h>

namespace SHEngine {

	enum class DispatchMode : uint8_t {
		Threads,		// 総スレッド数を指定 (グループ数はnumthreadsで割って切り上げ)
		Groups,			// スレッドグループ数を直接指定
		ResourceCount,	// 指定したピンにつながったリソースの要素数をXのスレッド数にする
		ArgumentCount,	// ComputeTrigger::SetCountで渡された数をXのスレッド数にする
	};

	// @brief ComputeShader 1本 = Dispatch 1回
	class DispatchNode : public GraphNode {
	public:

		static constexpr std::string_view kTypeName = "Dispatch";
		// Dispatchの1次元あたりの上限
		static constexpr uint32_t kMaxGroupCount = 65535;

		std::string_view GetTypeName() const override { return kTypeName; }
		bool HasExecInput() const override { return true; }
		bool HasExecOutput() const override { return true; }
		bool IsEnabled() const override { return enabled; }

		// @brief シェーダーのリフレクションからピンを作り直す
		void RefreshPins() override;
		void Execute(GraphExecution& execution) override;
		const std::string& GetConfigError() const override { return shaderError_; }

		void Save(BinaryManager& bin) const override;
		void Load(BinaryManager& bin) override;

		void BuildView(GraphNodeView& view, ComputeGraph& graph) override;
		void DrawProperties(ComputeGraph& graph) override;
		void DrawContextMenu(ComputeGraph& graph) override;

		// @brief Dispatchするスレッドグループ数を計算する。0なら実行しない
		// @param outClampedAxis 上限(各軸65535グループ)を超えて切り詰めた軸 (0~2)。超えていなければ-1
		void ComputeGroupCount(ComputeGraph& graph, const ComputeArguments& arguments, uint32_t outGroups[3], int* outClampedAxis = nullptr);

		const uint32_t* GetNumThreads() const { return numThreads_; }

		// ---- 設定 (保存する) ----
		std::string shaderName;				// Assets/Shader/Compute/以下のファイル名 (例: "Particle/Update.CS.hlsl")
		bool enabled = true;
		DispatchMode dispatchMode = DispatchMode::Threads;
		uint32_t dispatchSize[3] = { 1, 1, 1 };
		GraphPinKey countPin;				// ResourceCount: 要素数を使うピン
		std::string countArgument;			// ArgumentCount: 数の名前
		uint32_t samplerID = uint32_t(PSO::SamplerID::Default);	// シェーダーがサンプラーを使う場合のSamplerID(ORの組み合わせ)

	private:

		// @brief シェーダーをファイルから読み直してコンパイルし直す
		void Recompile(ComputeGraph& graph);

		// ---- 実行時の情報 (保存しない) ----
		uint32_t numThreads_[3] = { 1, 1, 1 };
		bool useBindlessTexture_ = false;	// 上限なしのテクスチャ配列(t8~)を使うか
		bool useSampler_ = false;
		std::string shaderError_;			// リフレクションで見つかった、実行できない理由
		std::unique_ptr<ComputeObject> computeObject_;
	};

}
