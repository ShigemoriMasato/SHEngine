#pragma once
#include <Compute/Graph/Node/GraphNode.h>

namespace SHEngine {

	// @brief ループの始まり。対応するLoopEndまでの間を指定回数くり返す
	// @note 実行順(next)でLoopBegin → ... → LoopEnd の順に並べる。入れ子にもできる(内側から対応を取る)。
	//       ピンポン(A→B, B→A)は、中に「A読み/B書き」と「B読み/A書き」の2ノードを置いて、回数を半分にする
	class LoopBeginNode : public GraphNode {
	public:

		static constexpr std::string_view kTypeName = "LoopBegin";
		// 1回のループの回数の上限(書き間違いで止まらないようにする)
		static constexpr uint32_t kMaxCount = 4096;

		std::string_view GetTypeName() const override { return kTypeName; }
		bool HasExecInput() const override { return true; }
		bool HasExecOutput() const override { return true; }
		bool OpensBlock() const override { return true; }

		void Execute(GraphExecution& execution) override;

		void Save(BinaryManager& bin) const override;
		void Load(BinaryManager& bin) override;

		void BuildView(GraphNodeView& view, ComputeGraph& graph) override;
		void DrawProperties(ComputeGraph& graph) override;

		// @brief LoopEndから呼ばれる。もう1周するならtrue
		bool NextIteration();

		// ---- 設定 (保存する) ----
		uint32_t count = 1;			// くり返す回数
		std::string countArgument;	// 空でなければ、ComputeTrigger::SetCountで渡された数を回数にする

	private:

		// @brief 今回の回数。countArgumentの数がSetCountされていなければfalse
		bool ResolveCount(const ComputeArguments& arguments, uint32_t& outCount) const;

		uint32_t remaining_ = 0;	// 実行中の残り回数
	};

	// @brief ループの終わり。対応するLoopBeginの次へ戻る
	class LoopEndNode : public GraphNode {
	public:

		static constexpr std::string_view kTypeName = "LoopEnd";

		std::string_view GetTypeName() const override { return kTypeName; }
		bool HasExecInput() const override { return true; }
		bool HasExecOutput() const override { return true; }
		bool ClosesBlock() const override { return true; }

		void Execute(GraphExecution& execution) override;

		void BuildView(GraphNodeView& view, ComputeGraph& graph) override;
		void DrawProperties(ComputeGraph& graph) override;
	};

}
