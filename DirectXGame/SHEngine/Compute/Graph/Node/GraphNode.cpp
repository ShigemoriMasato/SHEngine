#include "GraphNode.h"
#include <Compute/Graph/ComputeGraph.h>
#include <Compute/Graph/Node/ArgumentNode.h>
#include <Compute/Graph/Node/DispatchNode.h>
#include <Compute/Graph/Node/LoopNode.h>
#include <Compute/Graph/Node/ResourceNode.h>
#include <Compute/Graph/Node/TriggerNode.h>
#include <format>

using namespace SHEngine;

// ============================================================
// GraphNodeView
// ============================================================

int GraphNodeView::AddRow(const std::string& text, uint32_t color) {
	rows_.push_back({ text, color });
	return int(rows_.size()) - 1;
}

// ============================================================
// GraphNode
// ============================================================

GPUBuffer* GraphNode::PreviewSource(ComputeGraph& /*graph*/) {
	static const ComputeArguments kEmpty;
	return ResolveSource(kEmpty);
}

std::string GraphNode::DescribeMissingSource() const {
	return std::format("\"{}\" ノードからバッファを得られません", GetTypeName());
}

const std::string& GraphNode::GetConfigError() const {
	static const std::string kEmpty;
	return kEmpty;
}

// ============================================================
// GraphNodeRegistry
// ============================================================

namespace {

	std::vector<GraphNodeRegistry::Entry>& Entries() {
		static std::vector<GraphNodeRegistry::Entry> entries;
		return entries;
	}

	// @brief 組み込みのノードを登録する。新しいノードを作ったらここに1行足す
	// @note 静的変数のコンストラクタで自動登録する方式は、静的ライブラリだとリンカに消されることがあるため使わない
	void RegisterBuiltinNodes() {
		// 追加方法が専用のもの(メニュー名なし)
		GraphNodeRegistry::Register<TriggerNode>();
		GraphNodeRegistry::Register<DispatchNode>();
		GraphNodeRegistry::Register<ResourceNode>();
		GraphNodeRegistry::Register<ArgumentNode>();
		// 「ノードを追加」メニューに出すもの
		GraphNodeRegistry::Register<LoopBeginNode>("制御/Loop (始まり)");
		GraphNodeRegistry::Register<LoopEndNode>("制御/LoopEnd (終わり)");
	}

	void EnsureRegistered() {
		static bool registered = false;
		if (!registered) {
			registered = true;
			RegisterBuiltinNodes();
		}
	}

}

void GraphNodeRegistry::Add(Entry entry) {
	auto& entries = Entries();
	for (auto& existing : entries) {
		if (existing.typeName == entry.typeName) {
			existing = std::move(entry);
			return;
		}
	}
	entries.push_back(std::move(entry));
}

std::unique_ptr<GraphNode> GraphNodeRegistry::Create(std::string_view typeName) {
	EnsureRegistered();
	for (const auto& entry : Entries()) {
		if (entry.typeName == typeName) {
			return entry.create();
		}
	}
	return nullptr;
}

const std::vector<GraphNodeRegistry::Entry>& GraphNodeRegistry::GetEntries() {
	EnsureRegistered();
	return Entries();
}
