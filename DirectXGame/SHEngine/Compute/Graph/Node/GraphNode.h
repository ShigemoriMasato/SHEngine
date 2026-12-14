#pragma once
#include <Render/Buffer/ResourceRegistry.h>
#include <Utility/Vector.h>
#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

class BinaryManager;

namespace SHEngine {

	class ComputeGraph;
	class GraphExecution;

	using GraphNodeID = uint32_t;
	inline constexpr GraphNodeID kInvalidNodeID = 0;

	// @brief ComputeShaderのレジスタ1つ分(ノードの入力ピン)を表すキー
	// @note シェーダーを書き換えても同じ割り当てを保てるよう、(種類, レジスタ番号) → (種類, 変数名) の順で照合する
	struct GraphPinKey {
		SlotRequest::Type type = SlotRequest::Type::CBV;
		uint32_t registerIndex = 0;
		std::string name;

		// @brief 種類とレジスタ番号が同じか
		bool SameRegister(const GraphPinKey& other) const { return type == other.type && registerIndex == other.registerIndex; }
		// @brief 種類と変数名が同じか
		bool SameName(const GraphPinKey& other) const { return type == other.type && name == other.name; }
	};

	// @brief ノードの入力ピン(リソースを受け取る口)
	struct GraphPin {
		GraphPinKey key;
		SlotRequest request;
	};

	// @brief 何もつながっていないピンに使うバッファ(ComputeTrigger::BindDefault)
	struct DefaultBinding {
		GPUBuffer* buffer = nullptr;
		std::string label;	// ノード画面に表示する名前
	};

	// @brief ComputeTriggerからグラフへ渡す値
	struct ComputeArguments {
		std::unordered_map<std::string, GPUBuffer*> buffers;
		std::unordered_map<std::string, uint32_t> counts;
		// (ピンの種類, レジスタ番号) → 既定のバッファ
		std::map<std::pair<SlotRequest::Type, uint32_t>, DefaultBinding> defaults;

		// @brief ピンの既定のバッファ。テクスチャのピンはSRV/UAVの既定も見る
		const DefaultBinding* FindDefault(const GraphPinKey& key, bool writable = false) const {
			auto it = defaults.find({ key.type, key.registerIndex });
			if (it == defaults.end() && key.type == SlotRequest::Type::Texture) {
				it = defaults.find({ writable ? SlotRequest::Type::UAV : SlotRequest::Type::SRV, key.registerIndex });
			}
			return it != defaults.end() && it->second.buffer ? &it->second : nullptr;
		}
		// @brief SetCountで渡された数。なければnullptr
		const uint32_t* FindCount(const std::string& name) const {
			auto it = counts.find(name);
			return it != counts.end() ? &it->second : nullptr;
		}
	};

	// @brief ImGuiに依存しない色 (IM_COL32と同じ並び)
	constexpr uint32_t GraphColor(uint32_t r, uint32_t g, uint32_t b, uint32_t a = 255) {
		return (a << 24) | (b << 16) | (g << 8) | r;
	}

	// @brief ノード画面に描く内容。ノードがBuildViewで行とピンを積み、エディタが配置・描画する
	class GraphNodeView {
	public:

		static constexpr uint32_t kTextColor = GraphColor(230, 230, 230);
		static constexpr uint32_t kDimTextColor = GraphColor(150, 150, 150);
		static constexpr uint32_t kInfoTextColor = GraphColor(170, 170, 200);
		static constexpr uint32_t kErrorColor = GraphColor(240, 80, 80);
		static constexpr uint32_t kExecColor = GraphColor(235, 235, 235);
		static constexpr uint32_t kOutputColor = GraphColor(200, 200, 200);
		static constexpr uint32_t kUnknownColor = GraphColor(230, 210, 80);

		enum class PinKind : uint8_t { ExecIn, ExecOut, Input, Output };

		struct Row {
			std::string text;
			uint32_t color = kTextColor;
		};
		struct Pin {
			PinKind kind = PinKind::ExecIn;
			int row = -1;			// -1ならヘッダーの高さ
			GraphPinKey key;		// Inputのみ
			uint32_t color = kOutputColor;
			bool missing = false;	// シェーダーから消えたレジスタにつながっているリンク
		};

		std::string title;
		uint32_t headerColor = GraphColor(70, 70, 80);

		// @brief 行を追加して、その行番号を返す
		int AddRow(const std::string& text, uint32_t color = kTextColor);
		// @brief 実行順の入口・出口(ヘッダーの左右)
		void AddExecInput() { pins_.push_back({ PinKind::ExecIn, -1, {}, kExecColor }); }
		void AddExecOutput() { pins_.push_back({ PinKind::ExecOut, -1, {}, kExecColor }); }
		// @brief リソースを受け取るピン(行の左)
		void AddInputPin(int row, const GraphPinKey& key, uint32_t color, bool missing = false) { pins_.push_back({ PinKind::Input, row, key, color, missing }); }
		// @brief リソースを出すピン(行の右)
		void AddOutputPin(int row, uint32_t color) { pins_.push_back({ PinKind::Output, row, {}, color }); }

		const std::vector<Row>& GetRows() const { return rows_; }
		const std::vector<Pin>& GetPins() const { return pins_; }

	private:
		std::vector<Row> rows_;
		std::vector<Pin> pins_;
	};

	// @brief ComputeGraphのノードの基底クラス。種類ごとに派生させ、GraphNodeRegistryに登録する
	// @note 新しいノードを作るとき:
	//       1. GraphNodeを継承し、GetTypeName / BuildView と、必要な仮想関数をオーバーライドする
	//       2. GraphNodeRegistry.cpp の RegisterBuiltinNodes に1行追加する
	class GraphNode {
	public:

		virtual ~GraphNode() = default;

		// @brief 保存とメニューで使う種類の名前。派生クラスごとに一意にすること
		// @note 変えると、保存済みのグラフでそのノードが読めなくなる
		virtual std::string_view GetTypeName() const = 0;

		GraphNodeID GetID() const { return id_; }

		Vector2 position;
		GraphNodeID next = kInvalidNodeID;	// 次に実行するノード (HasExecOutputのときだけ使う)

		// ---- 性質 ----

		// @brief 実行順の入口を持つか (前のノードから実行される)
		virtual bool HasExecInput() const { return false; }
		// @brief 実行順の出口を持つか (nextを持つ)
		virtual bool HasExecOutput() const { return false; }
		// @brief リソースを出すピンを持つか
		virtual bool HasResourceOutput() const { return false; }
		// @brief 削除できるか
		virtual bool CanDelete() const { return true; }
		// @brief ブロックの始まり・終わりか (LoopBegin/LoopEndなど)。実行順で対応を取り、GraphExecution::GetMatchIndexで引ける
		virtual bool OpensBlock() const { return false; }
		virtual bool ClosesBlock() const { return false; }
		// @brief 無効なノードは実行されない
		virtual bool IsEnabled() const { return true; }

		// ---- ピン ----

		// @brief リソースを受け取るピン (register昇順)
		const std::vector<GraphPin>& GetPins() const { return pins_; }
		// @brief ピンを作り直す。リンクのキーの付け替えはComputeGraph側で行う
		virtual void RefreshPins() {}

		// ---- 出力 ----

		// @brief 出力ピンが指すバッファ
		virtual GPUBuffer* ResolveSource(const ComputeArguments& /*arguments*/) { return nullptr; }
		// @brief エディタ表示用に、出力ピンが指すバッファ (実行時の引数がなくても分かる範囲で)
		virtual GPUBuffer* PreviewSource(ComputeGraph& graph);
		// @brief ResolveSourceでバッファを得られなかった理由 (つないだ先のノードの状態に出す)
		virtual std::string DescribeMissingSource() const;

		// ---- 実行 ----

		// @brief 実行順でこのノードに来たときに呼ばれる
		virtual void Execute(GraphExecution& /*execution*/) {}

		// @brief 設定の誤りなど、実行しなくても分かる問題 (なければ空)
		virtual const std::string& GetConfigError() const;
		// @brief 最後に実行したときの問題 (なければ空)
		const std::string& GetStatus() const { return status_; }
		// @brief 最後に実行したフレーム (未実行ならUINT32_MAX)
		uint32_t GetLastExecuteFrame() const { return lastExecuteFrame_; }

		// ---- 保存 ----

		// @brief ノード固有の値を書き込む。id・position・nextはComputeGraphが書く
		virtual void Save(BinaryManager& /*bin*/) const {}
		// @brief Saveで書いた値を同じ順で読む
		virtual void Load(BinaryManager& /*bin*/) {}

		// ---- エディタ (USE_IMGUIが無効なら呼ばれない) ----

		// @brief ノード画面に描く内容を積む
		virtual void BuildView(GraphNodeView& view, ComputeGraph& graph) = 0;
		// @brief 選択中にサイドパネルへ描く
		virtual void DrawProperties(ComputeGraph& /*graph*/) {}
		// @brief 右クリックメニューの先頭に足す項目
		virtual void DrawContextMenu(ComputeGraph& /*graph*/) {}

	protected:

		friend class ComputeGraph;
		friend class GraphExecution;

		GraphNodeID id_ = kInvalidNodeID;
		std::vector<GraphPin> pins_;
		std::string status_;
		uint32_t lastExecuteFrame_ = UINT32_MAX;
	};

	// @brief ノードの種類の一覧。種類の名前からノードを作る(読み込み・追加メニュー用)
	class GraphNodeRegistry {
	public:

		struct Entry {
			std::string typeName;
			std::string menuLabel;		// 「ノードを追加」メニューの表示名。空ならメニューに出さない(専用の追加方法があるもの)
			std::function<std::unique_ptr<GraphNode>()> create;
		};

		GraphNodeRegistry() = delete;

		// @brief 種類の名前からノードを作る。知らない名前ならnullptr
		static std::unique_ptr<GraphNode> Create(std::string_view typeName);
		static const std::vector<Entry>& GetEntries();

		// @brief 種類を登録する
		// @param menuLabel 空ならメニューに出さない
		template<class T>
		static void Register(const std::string& menuLabel = "") {
			std::string typeName(T().GetTypeName());
			Add({ typeName, menuLabel, [] { return std::make_unique<T>(); } });
		}

	private:
		static void Add(Entry entry);
	};

}
