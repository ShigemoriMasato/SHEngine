#pragma once
#include <Compute/Graph/Node/GraphNode.h>
#include <Compute/ComputeObject.h>
#include <Tool/Logger/Logger.h>
#include <cstdint>
#include <limits>
#include <map>
#include <memory>
#include <string>
#include <vector>

namespace SHEngine {

	class ICommandContext;
	class ComputeTrigger;
	namespace PSO { class CSPSOManager; }

	// @brief 出力ピンを持つノード(Resource/Argumentなど) → 入力ピン
	struct GraphLink {
		GraphNodeID from = kInvalidNodeID;
		GraphNodeID to = kInvalidNodeID;
		GraphPinKey pin;
	};

	// @brief ComputeShaderをどの順番で、どのリソースを割り当てて実行するかを表すグラフ。
	// @note ComputeTriggerの名前ごとに1つ作られ、"Compiled/Binary/ComputeGraph/<名前>.bin" に保存される。
	//       Releaseでは読み込んだ内容を実行するだけで、編集・保存は行わない。
	class ComputeGraph {
	public:

		using NodeMap = std::map<GraphNodeID, std::unique_ptr<GraphNode>>;

		explicit ComputeGraph(const std::string& name);

		const std::string& GetName() const { return name_; }

		// ---- ノード・リンクの編集 ----

		// @brief ノードを追加する。IDは自動で振る
		GraphNode& AddNode(std::unique_ptr<GraphNode> node, const Vector2& position);
		// @brief 種類を指定してノードを追加する
		template<class T>
		T& AddNode(const Vector2& position) {
			return static_cast<T&>(AddNode(std::make_unique<T>(), position));
		}
		// @brief ノードと、それにつながるリンクを削除する。CanDeleteがfalseのノードは削除できない
		void RemoveNode(GraphNodeID id);
		GraphNode* GetNode(GraphNodeID id);
		const GraphNode* GetNode(GraphNodeID id) const;
		// @brief 種類を指定して取得する。違う種類ならnullptr
		template<class T>
		T* GetNodeAs(GraphNodeID id) { return dynamic_cast<T*>(GetNode(id)); }
		GraphNode* GetTriggerNode();
		const NodeMap& GetNodes() const { return nodes_; }
		const std::vector<GraphLink>& GetLinks() const { return links_; }

		// @brief リソースをピンにつなぐ。既にそのピンにつながっているリンクは置き換える
		void Connect(GraphNodeID from, GraphNodeID to, const GraphPinKey& pin);
		// @brief ピンにつながっているリンクを外す
		void Disconnect(GraphNodeID to, const GraphPinKey& pin);
		// @brief ノードにつながっているリンクをすべて外す
		void DisconnectAll(GraphNodeID id);
		// @brief GetLinks() のインデックスでリンクを外す
		void RemoveLink(size_t index);
		// @brief 実行順をつなぐ。循環する場合は失敗する。toの他の前段は外れる
		bool SetNext(GraphNodeID from, GraphNodeID to);
		// @brief ピンにつながっているリンク
		const GraphLink* FindLink(GraphNodeID to, const GraphPinKey& pin) const;
		// @brief ノードのピンからキーに対応するものを探す
		static const GraphPin* FindPin(const GraphNode& node, const GraphPinKey& key);

		// @brief Triggerから実行順にたどったノード (Triggerは含まない)
		std::vector<GraphNodeID> GetExecutionOrder() const;

		// ---- コードから初期状態を作るためのヘルパー ----
		// 保存データがない(Dispatchノードがない)ときに、コードで既定のグラフを組み立てる用途。
		//   if (graph->HasNoDispatch()) {
		//       GraphNodeID id = graph->AppendDispatch("Particle/Update.CS.hlsl", "Particles");
		//       graph->ConnectArgument(id, SlotRequest::Type::UAV, 4, "Velocities");
		//   }

		// @brief Dispatchノードが1つもないか
		bool HasNoDispatch() const;
		// @brief 実行順の最後にDispatchノードを追加する
		// @param countArgument 空でなければ、Dispatch数をその引数の数(ArgumentCount)にする
		GraphNodeID AppendDispatch(const std::string& shaderName, const std::string& countArgument = "");
		// @brief 実行順の最後に、種類を指定してノードを追加する (LoopBeginNodeなど)
		template<class T>
		T& AppendNode() {
			const GraphNodeID last = FindLastInOrder();
			T& node = AddNode<T>(NextAppendPosition(last));
			if (last != kInvalidNodeID) {
				SetNext(last, node.GetID());
			}
			return node;
		}
		// @brief 引数ノード(同じ名前があれば再利用)をノードのピンにつなぐ
		void ConnectArgument(GraphNodeID dispatch, SlotRequest::Type type, uint32_t registerIndex, const std::string& argumentName);

		// @brief 編集したことを記録する(保存が必要になり、次の実行前にピンを作り直す)
		void MarkEdited();
		bool HasUnsavedChanges() const { return unsaved_; }

		// ---- ピン ----

		// @brief ノードのピンを作り直し、リンクのキーを付け替える
		void RefreshPins(GraphNode& node);
		// @brief 全ノードのピンを作り直す
		void RefreshAllPins();
		// @brief 次の実行前にピンを作り直す(シェーダーを再コンパイルしたときなど。保存は不要)
		void RequestRefresh() { needsRefresh_ = true; }

		// ---- 実行 ----

		// @brief Triggerから順にノードを実行する
		void Execute(ICommandContext* context, const ComputeArguments& arguments);
		// @brief ピンに割り当てるバッファ。リンクがあればその先、なければ既定のバッファ
		// @param outSource リンク先のノード(既定を使った場合はnullptr)
		GPUBuffer* ResolvePin(const GraphNode& node, const GraphPinKey& key, bool writable, const ComputeArguments& arguments, GraphNode** outSource = nullptr);
		// @brief ノードの状態を設定する。変わったときはログに出す
		void SetStatus(GraphNode& node, const std::string& status);

		// ---- 保存 ----

		// @return ファイルがあり、読み込めたらtrue
		bool Load();
		void Save();
		std::string GetFilePath() const { return "ComputeGraph/" + name_ + ".bin"; }

		// ---- エディタの表示状態 (保存する) ----
		Vector2 viewScroll;
		float viewZoom = 1.0f;

	private:

		// @brief Triggerノードだけの状態にする
		void Reset();
		// @brief 実行順の最後のノード (Dispatchがなければ Trigger)
		GraphNodeID FindLastInOrder();
		// @brief 実行順の最後のノードの右隣
		Vector2 NextAppendPosition(GraphNodeID last) const;
		// @brief バージョン2までの形式(全種類が同じ並び)でノードを1つ読む
		std::unique_ptr<GraphNode> LoadLegacyNode(BinaryManager& bin, uint32_t version);

		std::string name_;
		NodeMap nodes_;
		std::vector<GraphLink> links_;
		GraphNodeID nextNodeID_ = 1;

		bool unsaved_ = false;
		bool needsRefresh_ = true;

		Logger logger_ = GetLogger("Engine");
	};

	// @brief グラフを1回実行している間の状態。ノードのExecuteに渡される
	// @note 実行順(Triggerから一直線)を配列にして先頭から実行する。JumpToで次に実行する位置を変えられる(ループなど)
	class GraphExecution {
	public:

		static constexpr size_t npos = std::numeric_limits<size_t>::max();
		// 1回の実行で実行するノード数の上限(ループの書き間違いで止まらないようにする)
		static constexpr uint32_t kMaxSteps = 100000;

		GraphExecution(ComputeGraph& graph, ICommandContext* context, const ComputeArguments& arguments, std::vector<GraphNode*> order);

		ComputeGraph& GetGraph() { return graph_; }
		ICommandContext* GetContext() { return context_; }
		const ComputeArguments& GetArguments() const { return arguments_; }

		// @brief 実行中のノードの、実行順での位置
		size_t GetCurrentIndex() const { return current_; }
		// @brief 実行順での位置にあるノード。範囲外ならnullptr
		GraphNode* GetNodeAt(size_t index) const { return index < order_.size() ? order_[index] : nullptr; }
		// @brief ブロックの対応する位置 (始まりなら終わり、終わりなら始まり)。対応がなければnpos
		size_t GetMatchIndex(size_t index) const { return index < matches_.size() ? matches_[index] : npos; }
		// @brief 次に実行する位置を変える (呼ばなければ次の位置へ進む)
		void JumpTo(size_t index) { next_ = index; }

		// @brief ノードの状態を設定する (空で問題なし)
		void SetStatus(GraphNode& node, const std::string& status) { graph_.SetStatus(node, status); }
		// @brief ノードを実行したことを記録する
		void MarkExecuted(GraphNode& node);

		// @brief 先頭から実行する
		void Run();

	private:

		ComputeGraph& graph_;
		ICommandContext* context_ = nullptr;
		const ComputeArguments& arguments_;
		std::vector<GraphNode*> order_;
		std::vector<size_t> matches_;
		size_t current_ = 0;
		size_t next_ = 0;
	};

	// @brief 全ComputeGraphと、生存中のComputeTriggerを管理する
	class ComputeGraphRegistry {
	public:

		ComputeGraphRegistry() = delete;

		// @brief Engineが呼ぶ
		static void StaticInitialize(PSO::CSPSOManager* psoManager);
		static PSO::CSPSOManager* GetPSOManager();

		// @brief 名前のグラフを取得する。なければファイルから読み込み、ファイルもなければ新しく作る
		static ComputeGraph* GetOrLoad(const std::string& name);
		// @brief 読み込み済みのグラフを取得する。なければnullptr
		static ComputeGraph* Find(const std::string& name);
		static std::map<std::string, std::unique_ptr<ComputeGraph>>& GetGraphs();

		// ---- ComputeTrigger (コンストラクタ・デストラクタから呼ばれる) ----
		static void AddTrigger(ComputeTrigger* trigger);
		static void RemoveTrigger(ComputeTrigger* trigger);
		static const std::vector<ComputeTrigger*>& GetTriggers();

		// @brief ノード編集画面 ("ComputeGraph" ウィンドウ)。USE_IMGUIが無効なら何もしない
		static void DrawImGui();
	};

}
