#include "ComputeGraph.h"
#include "ComputeTrigger.h"
#include <Compute/Graph/Node/ArgumentNode.h>
#include <Compute/Graph/Node/DispatchNode.h>
#include <Compute/Graph/Node/ResourceNode.h>
#include <Compute/Graph/Node/TriggerNode.h>
#include <Compute/PSO/CSPSOManager.h>
#include <Core/Command/ICommandContext.h>
#include <Tool/Binary/BinaryManager.h>
#include <algorithm>
#include <format>
#include <set>

using namespace SHEngine;

namespace {

	// 保存形式のバージョン。形式を変えたら上げる
	// 1: 初版 / 2: DispatchノードにsamplerIDを追加
	// 3: ノードをクラスに分け、種類の名前 + ノードごとの値(バイナリ)で保存する
	constexpr uint32_t kFormatVersion = 3;
	constexpr uint32_t kMinFormatVersion = 1;
	// バージョン2までの種類の番号
	enum class LegacyKind : uint8_t { Trigger, Dispatch, Resource, Argument };

	struct RegistryState {
		PSO::CSPSOManager* psoManager = nullptr;
		std::map<std::string, std::unique_ptr<ComputeGraph>> graphs;
		std::vector<ComputeTrigger*> triggers;
	};

	RegistryState& State() {
		static RegistryState state;
		return state;
	}

}

// ============================================================
// ComputeGraph
// ============================================================

ComputeGraph::ComputeGraph(const std::string& name) : name_(name) {
	Reset();
}

void ComputeGraph::Reset() {
	nodes_.clear();
	links_.clear();
	nextNodeID_ = 1;
	viewScroll = { 0.0f, 0.0f };
	viewZoom = 1.0f;
	AddNode<TriggerNode>({ 40.0f, 80.0f });
	needsRefresh_ = true;
}

GraphNode& ComputeGraph::AddNode(std::unique_ptr<GraphNode> node, const Vector2& position) {
	GraphNodeID id = nextNodeID_++;
	node->id_ = id;
	node->position = position;
	GraphNode& result = *node;
	nodes_[id] = std::move(node);
	MarkEdited();
	return result;
}

void ComputeGraph::RemoveNode(GraphNodeID id) {
	auto it = nodes_.find(id);
	if (it == nodes_.end() || !it->second->CanDelete()) {
		return;
	}
	// 実行順を詰める(前段 → 削除するノードの次)
	GraphNodeID next = it->second->next;
	for (auto& [otherID, other] : nodes_) {
		if (other->next == id) {
			other->next = next;
		}
	}
	DisconnectAll(id);
	nodes_.erase(it);
	MarkEdited();
}

GraphNode* ComputeGraph::GetNode(GraphNodeID id) {
	auto it = nodes_.find(id);
	return it != nodes_.end() ? it->second.get() : nullptr;
}

const GraphNode* ComputeGraph::GetNode(GraphNodeID id) const {
	auto it = nodes_.find(id);
	return it != nodes_.end() ? it->second.get() : nullptr;
}

GraphNode* ComputeGraph::GetTriggerNode() {
	for (auto& [id, node] : nodes_) {
		if (dynamic_cast<TriggerNode*>(node.get())) {
			return node.get();
		}
	}
	return nullptr;
}

void ComputeGraph::Connect(GraphNodeID from, GraphNodeID to, const GraphPinKey& pin) {
	Disconnect(to, pin);
	links_.push_back({ from, to, pin });
	MarkEdited();
}

void ComputeGraph::Disconnect(GraphNodeID to, const GraphPinKey& pin) {
	auto removed = std::remove_if(links_.begin(), links_.end(), [&](const GraphLink& link) {
		return link.to == to && link.pin.SameRegister(pin);
		});
	if (removed != links_.end()) {
		links_.erase(removed, links_.end());
		MarkEdited();
	}
}

void ComputeGraph::DisconnectAll(GraphNodeID id) {
	auto removed = std::remove_if(links_.begin(), links_.end(), [&](const GraphLink& link) {
		return link.from == id || link.to == id;
		});
	if (removed != links_.end()) {
		links_.erase(removed, links_.end());
		MarkEdited();
	}
}

void ComputeGraph::RemoveLink(size_t index) {
	if (index < links_.size()) {
		links_.erase(links_.begin() + index);
		MarkEdited();
	}
}

bool ComputeGraph::SetNext(GraphNodeID from, GraphNodeID to) {
	GraphNode* fromNode = GetNode(from);
	if (!fromNode || !fromNode->HasExecOutput()) {
		return false;
	}
	if (to != kInvalidNodeID) {
		GraphNode* toNode = GetNode(to);
		if (!toNode || !toNode->HasExecInput() || to == from) {
			return false;
		}
		// toから先をたどってfromに戻ってくるなら循環する
		std::set<GraphNodeID> visited;
		for (GraphNodeID cursor = to; cursor != kInvalidNodeID && visited.insert(cursor).second;) {
			if (cursor == from) {
				return false;
			}
			const GraphNode* node = GetNode(cursor);
			cursor = node ? node->next : kInvalidNodeID;
		}
		// 前段は1つだけにする
		for (auto& [id, node] : nodes_) {
			if (node->next == to) {
				node->next = kInvalidNodeID;
			}
		}
	}
	fromNode->next = to;
	MarkEdited();
	return true;
}

const GraphLink* ComputeGraph::FindLink(GraphNodeID to, const GraphPinKey& pin) const {
	for (const auto& link : links_) {
		if (link.to == to && link.pin.SameRegister(pin)) {
			return &link;
		}
	}
	return nullptr;
}

const GraphPin* ComputeGraph::FindPin(const GraphNode& node, const GraphPinKey& key) {
	for (const auto& pin : node.GetPins()) {
		if (pin.key.SameRegister(key)) {
			return &pin;
		}
	}
	for (const auto& pin : node.GetPins()) {
		if (!key.name.empty() && pin.key.SameName(key)) {
			return &pin;
		}
	}
	return nullptr;
}

std::vector<GraphNodeID> ComputeGraph::GetExecutionOrder() const {
	std::vector<GraphNodeID> order;
	const GraphNode* trigger = nullptr;
	for (const auto& [id, node] : nodes_) {
		if (dynamic_cast<const TriggerNode*>(node.get())) {
			trigger = node.get();
			break;
		}
	}
	if (!trigger) {
		return order;
	}
	std::set<GraphNodeID> visited;
	for (GraphNodeID cursor = trigger->next; cursor != kInvalidNodeID && visited.insert(cursor).second;) {
		const GraphNode* node = GetNode(cursor);
		if (!node || !node->HasExecInput()) {
			break;
		}
		order.push_back(cursor);
		cursor = node->HasExecOutput() ? node->next : kInvalidNodeID;
	}
	return order;
}

bool ComputeGraph::HasNoDispatch() const {
	for (const auto& [id, node] : nodes_) {
		if (dynamic_cast<const DispatchNode*>(node.get())) {
			return false;
		}
	}
	return true;
}

GraphNodeID ComputeGraph::FindLastInOrder() {
	std::vector<GraphNodeID> order = GetExecutionOrder();
	if (!order.empty()) {
		return order.back();
	}
	GraphNode* trigger = GetTriggerNode();
	return trigger ? trigger->GetID() : kInvalidNodeID;
}

Vector2 ComputeGraph::NextAppendPosition(GraphNodeID last) const {
	const GraphNode* node = GetNode(last);
	return node ? Vector2{ node->position.x + 320.0f, node->position.y } : Vector2{ 360.0f, 80.0f };
}

GraphNodeID ComputeGraph::AppendDispatch(const std::string& shaderName, const std::string& countArgument) {
	DispatchNode& node = AppendNode<DispatchNode>();
	node.shaderName = shaderName;
	if (!countArgument.empty()) {
		node.dispatchMode = DispatchMode::ArgumentCount;
		node.countArgument = countArgument;
	}
	return node.GetID();
}

void ComputeGraph::ConnectArgument(GraphNodeID dispatch, SlotRequest::Type type, uint32_t registerIndex, const std::string& argumentName) {
	if (!GetNode(dispatch)) {
		return;
	}

	GraphNodeID source = kInvalidNodeID;
	int argumentCount = 0;
	for (const auto& [id, node] : nodes_) {
		const ArgumentNode* argument = dynamic_cast<const ArgumentNode*>(node.get());
		if (!argument) continue;
		++argumentCount;
		if (argument->argumentName == argumentName) {
			source = id;
		}
	}
	if (source == kInvalidNodeID) {
		// 引数ノードはTriggerの下に縦に並べる
		const GraphNode* trigger = GetTriggerNode();
		Vector2 position = trigger ? Vector2{ trigger->position.x, trigger->position.y + 120.0f + 70.0f * float(argumentCount) } : Vector2{ 40.0f, 200.0f };
		ArgumentNode& node = AddNode<ArgumentNode>(position);
		node.argumentName = argumentName;
		source = node.GetID();
	}
	// 変数名はピンを作るときに付け替えられる(レジスタで照合する)
	Connect(source, dispatch, { type, registerIndex, "" });
}

void ComputeGraph::MarkEdited() {
	unsaved_ = true;
	needsRefresh_ = true;
}

// ============================================================
// ピン
// ============================================================

void ComputeGraph::RefreshPins(GraphNode& node) {
	node.RefreshPins();

	// リンクのキーを新しいピンに付け替える(変数名だけ変わった、レジスタだけ変わったなど)
	for (auto& link : links_) {
		if (link.to != node.GetID()) {
			continue;
		}
		if (const GraphPin* pin = FindPin(node, link.pin)) {
			link.pin = pin->key;
		}
	}
}

void ComputeGraph::RefreshAllPins() {
	for (auto& [id, node] : nodes_) {
		RefreshPins(*node);
	}
	needsRefresh_ = false;
}

// ============================================================
// 実行
// ============================================================

void ComputeGraph::SetStatus(GraphNode& node, const std::string& status) {
	if (node.status_ != status && !status.empty()) {
		logger_->warn("ComputeGraph \"{}\" ノード{} ({}): {}", name_, node.GetID(), node.GetTypeName(), status);
	}
	node.status_ = status;
}

GPUBuffer* ComputeGraph::ResolvePin(const GraphNode& node, const GraphPinKey& key, bool writable, const ComputeArguments& arguments, GraphNode** outSource) {
	if (outSource) *outSource = nullptr;
	if (const GraphLink* link = FindLink(node.GetID(), key)) {
		GraphNode* source = GetNode(link->from);
		if (outSource) *outSource = source;
		return source ? source->ResolveSource(arguments) : nullptr;
	}
	const DefaultBinding* binding = arguments.FindDefault(key, writable);
	return binding ? binding->buffer : nullptr;
}

void ComputeGraph::Execute(ICommandContext* context, const ComputeArguments& arguments) {
	if (needsRefresh_) {
		RefreshAllPins();
	}

	std::vector<GraphNode*> order;
	for (GraphNodeID id : GetExecutionOrder()) {
		order.push_back(GetNode(id));
	}
	GraphExecution execution(*this, context, arguments, std::move(order));
	execution.Run();
}

// ============================================================
// GraphExecution
// ============================================================

GraphExecution::GraphExecution(ComputeGraph& graph, ICommandContext* context, const ComputeArguments& arguments, std::vector<GraphNode*> order)
	: graph_(graph), context_(context), arguments_(arguments), order_(std::move(order)) {
	// ブロックの始まりと終わりの対応を取る(内側から)
	matches_.assign(order_.size(), npos);
	std::vector<size_t> open;
	for (size_t i = 0; i < order_.size(); ++i) {
		if (order_[i]->OpensBlock()) {
			open.push_back(i);
		} else if (order_[i]->ClosesBlock() && !open.empty()) {
			matches_[i] = open.back();
			matches_[open.back()] = i;
			open.pop_back();
		}
	}
}

void GraphExecution::MarkExecuted(GraphNode& node) {
	node.lastExecuteFrame_ = GPUBuffer::GetCurrentFrame();
}

void GraphExecution::Run() {
	uint32_t steps = 0;
	for (current_ = 0; current_ < order_.size();) {
		if (++steps > kMaxSteps) {
			graph_.SetStatus(*order_[current_], std::format("1回の実行で{}ノードを超えたため打ち切りました", kMaxSteps));
			break;
		}
		next_ = current_ + 1;
		GraphNode& node = *order_[current_];
		if (node.IsEnabled()) {
			node.Execute(*this);
		}
		current_ = next_;
	}
}

// ============================================================
// 保存
// ============================================================

std::unique_ptr<GraphNode> ComputeGraph::LoadLegacyNode(BinaryManager& bin, uint32_t version) {
	// バージョン2までは、種類に関係なく全項目が同じ並びで入っている
	uint8_t kind = 0;
	GraphNodeID id = kInvalidNodeID;
	Vector2 position;
	GraphNodeID next = kInvalidNodeID;
	bin.Reverse(kind);
	bin.Reverse(id);
	bin.Reverse(position);
	bin.Reverse(next);

	auto dispatch = std::make_unique<DispatchNode>();
	bin.Reverse(dispatch->shaderName);
	bin.Reverse(dispatch->enabled);
	uint8_t mode = 0;
	bin.Reverse(mode);
	dispatch->dispatchMode = DispatchMode(mode);
	for (int axis = 0; axis < 3; ++axis) {
		bin.Reverse(dispatch->dispatchSize[axis]);
	}
	uint8_t countPinType = 0;
	bin.Reverse(countPinType);
	dispatch->countPin.type = SlotRequest::Type(countPinType);
	bin.Reverse(dispatch->countPin.registerIndex);
	bin.Reverse(dispatch->countPin.name);
	bin.Reverse(dispatch->countArgument);
	uint8_t source = 0;
	std::string resourceName;
	std::string argumentName;
	bin.Reverse(source);
	bin.Reverse(resourceName);
	bin.Reverse(argumentName);
	// v2 で samplerID を追加
	if (version >= 2) {
		bin.Reverse(dispatch->samplerID);
	}

	std::unique_ptr<GraphNode> node;
	switch (LegacyKind(kind)) {
	case LegacyKind::Trigger:
		node = std::make_unique<TriggerNode>();
		break;
	case LegacyKind::Dispatch:
		node = std::move(dispatch);
		break;
	case LegacyKind::Resource:
	{
		auto resource = std::make_unique<ResourceNode>();
		resource->SetResourceName(ResourceRef::Source(source), resourceName);
		node = std::move(resource);
		break;
	}
	case LegacyKind::Argument:
	{
		auto argument = std::make_unique<ArgumentNode>();
		argument->argumentName = argumentName;
		node = std::move(argument);
		break;
	}
	default:
		return nullptr;
	}
	node->id_ = id;
	node->position = position;
	node->next = next;
	return node;
}

bool ComputeGraph::Load() {
	BinaryManager bin;
	if (!bin.Boot(GetFilePath())) {
		return false;
	}

	uint32_t version = 0;
	bin.Reverse(version);
	if (version < kMinFormatVersion || version > kFormatVersion) {
		logger_->error("ComputeGraph \"{}\": 保存形式のバージョンが違うため読み込めません ({} != {})", name_, version, kFormatVersion);
		return false;
	}

	// 並び: バージョン → 表示状態 → ノード → リンク。Saveと順番を揃えること
	nodes_.clear();
	links_.clear();

	bin.Reverse(nextNodeID_);
	bin.Reverse(viewScroll);
	bin.Reverse(viewZoom);

	uint32_t nodeCount = 0;
	bin.Reverse(nodeCount);
	for (uint32_t i = 0; i < nodeCount && !bin.IsFailed(); ++i) {
		if (version < 3) {
			if (auto node = LoadLegacyNode(bin, version)) {
				const GraphNodeID id = node->GetID();
				nodes_[id] = std::move(node);
			}
			continue;
		}

		// 種類の名前 → 共通の値 → ノードごとの値(1つの文字列にまとめてある)
		std::string typeName;
		GraphNodeID id = kInvalidNodeID;
		Vector2 position;
		GraphNodeID next = kInvalidNodeID;
		std::string payload;
		bin.Reverse(typeName);
		bin.Reverse(id);
		bin.Reverse(position);
		bin.Reverse(next);
		bin.Reverse(payload);
		if (bin.IsFailed()) {
			break;
		}

		std::unique_ptr<GraphNode> node = GraphNodeRegistry::Create(typeName);
		if (!node) {
			// 種類がなくなった・名前が変わった → そのノードだけ読み飛ばす
			logger_->warn("ComputeGraph \"{}\": 知らない種類のノード \"{}\" を読み飛ばしました (ID {})", name_, typeName, id);
			continue;
		}
		BinaryManager payloadBin;
		payloadBin.BootRawData(payload);
		node->Load(payloadBin);
		if (payloadBin.IsFailed()) {
			logger_->warn("ComputeGraph \"{}\": ノード{} ({}) の値の一部を読めませんでした", name_, id, typeName);
		}
		node->id_ = id;
		node->position = position;
		node->next = next;
		nodes_[id] = std::move(node);
	}

	uint32_t linkCount = 0;
	bin.Reverse(linkCount);
	for (uint32_t i = 0; i < linkCount && !bin.IsFailed(); ++i) {
		GraphLink link;
		uint8_t type = 0;
		bin.Reverse(link.from);
		bin.Reverse(link.to);
		bin.Reverse(type);
		link.pin.type = SlotRequest::Type(type);
		bin.Reverse(link.pin.registerIndex);
		bin.Reverse(link.pin.name);
		links_.push_back(link);
	}

	if (bin.IsFailed() || !GetTriggerNode()) {
		logger_->error("ComputeGraph \"{}\": ファイルが壊れているため読み込めません ({})", name_, GetFilePath());
		Reset();
		unsaved_ = false;
		return false;
	}

	// 読み飛ばしたノードを指す実行順・リンクを外す
	for (auto& [id, node] : nodes_) {
		if (node->next != kInvalidNodeID && !GetNode(node->next)) {
			node->next = kInvalidNodeID;
		}
	}
	std::erase_if(links_, [&](const GraphLink& link) { return !GetNode(link.from) || !GetNode(link.to); });
	for (const auto& [id, node] : nodes_) {
		nextNodeID_ = std::max(nextNodeID_, id + 1);
	}

	unsaved_ = false;
	needsRefresh_ = true;
	return true;
}

void ComputeGraph::Save() {
	BinaryManager bin;
	bin.Register(kFormatVersion);
	bin.Register(nextNodeID_);
	bin.Register(viewScroll);
	bin.Register(viewZoom);

	bin.Register(uint32_t(nodes_.size()));
	for (const auto& [id, node] : nodes_) {
		BinaryManager payload;
		node->Save(payload);
		bin.Register(std::string(node->GetTypeName()));
		bin.Register(node->GetID());
		bin.Register(node->position);
		bin.Register(node->next);
		bin.Register(payload.GetOutputRawData());
	}

	bin.Register(uint32_t(links_.size()));
	for (const auto& link : links_) {
		bin.Register(link.from);
		bin.Register(link.to);
		bin.Register(uint8_t(link.pin.type));
		bin.Register(link.pin.registerIndex);
		bin.Register(link.pin.name);
	}

	bin.Write(GetFilePath());
	unsaved_ = false;
	logger_->info("ComputeGraph \"{}\" を保存しました ({})", name_, GetFilePath());
}

// ============================================================
// ComputeGraphRegistry
// ============================================================

void ComputeGraphRegistry::StaticInitialize(PSO::CSPSOManager* psoManager) {
	State().psoManager = psoManager;
}

PSO::CSPSOManager* ComputeGraphRegistry::GetPSOManager() {
	return State().psoManager;
}

ComputeGraph* ComputeGraphRegistry::GetOrLoad(const std::string& name) {
	auto& graphs = State().graphs;
	auto it = graphs.find(name);
	if (it != graphs.end()) {
		return it->second.get();
	}
	auto graph = std::make_unique<ComputeGraph>(name);
	if (!graph->Load()) {
		// ファイルがない場合は、Triggerノードだけのグラフ(何も実行しない)から始める
		GetLogger("Engine")->info("ComputeGraph \"{}\": 保存データがないため新しく作成しました", name);
	}
	ComputeGraph* result = graph.get();
	graphs[name] = std::move(graph);
	return result;
}

ComputeGraph* ComputeGraphRegistry::Find(const std::string& name) {
	auto& graphs = State().graphs;
	auto it = graphs.find(name);
	return it != graphs.end() ? it->second.get() : nullptr;
}

std::map<std::string, std::unique_ptr<ComputeGraph>>& ComputeGraphRegistry::GetGraphs() {
	return State().graphs;
}

void ComputeGraphRegistry::AddTrigger(ComputeTrigger* trigger) {
	State().triggers.push_back(trigger);
}

void ComputeGraphRegistry::RemoveTrigger(ComputeTrigger* trigger) {
	auto& triggers = State().triggers;
	triggers.erase(std::remove(triggers.begin(), triggers.end(), trigger), triggers.end());
}

const std::vector<ComputeTrigger*>& ComputeGraphRegistry::GetTriggers() {
	return State().triggers;
}

// ============================================================
// ComputeTrigger
// ============================================================

ComputeTrigger::ComputeTrigger(const std::string& name) : name_(name) {
	graph_ = ComputeGraphRegistry::GetOrLoad(name);
	ComputeGraphRegistry::AddTrigger(this);
}

ComputeTrigger::~ComputeTrigger() {
	ComputeGraphRegistry::RemoveTrigger(this);
}

void ComputeTrigger::Bind(const std::string& argumentName, GPUBuffer* buffer) {
	if (buffer) {
		arguments_.buffers[argumentName] = buffer;
	} else {
		arguments_.buffers.erase(argumentName);
	}
}

void ComputeTrigger::SetCount(const std::string& countName, uint32_t count) {
	arguments_.counts[countName] = count;
}

void ComputeTrigger::BindDefault(BufferType bufferType, uint32_t registerIndex, GPUBuffer* buffer, const std::string& label) {
	SlotRequest::Type type = SlotRequest::Type::CBV;
	if (bufferType == BufferType::SRV) {
		type = SlotRequest::Type::SRV;
	} else if (bufferType == BufferType::UAV) {
		type = SlotRequest::Type::UAV;
	} else if (bufferType != BufferType::CBV) {
		GetLogger("Engine")->error("ComputeTrigger({})::BindDefault: BufferTypeはCBV/SRV/UAVのどれか1つを指定してください", name_);
		return;
	}
	if (buffer) {
		arguments_.defaults[{ type, registerIndex }] = { buffer, label.empty() ? buffer->GetName() : label };
	} else {
		arguments_.defaults.erase({ type, registerIndex });
	}
}

void ComputeTrigger::Fire(ICommandContext* context) {
	Fire(context, arguments_);
}

void ComputeTrigger::Fire(ICommandContext* context, const ComputeArguments& arguments) {
	if (!graph_ || !context) {
		return;
	}
	lastFireFrame_ = GPUBuffer::GetCurrentFrame();
	graph_->Execute(context, arguments);
}
