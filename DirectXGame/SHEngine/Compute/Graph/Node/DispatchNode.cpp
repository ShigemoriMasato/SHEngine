#include "DispatchNode.h"
#include <Compute/Graph/ComputeGraph.h>
#include <Compute/Graph/ComputeGraphEditorUtil.h>
#include <Compute/PSO/CSPSOManager.h>
#include <Tool/Binary/BinaryManager.h>
#include <algorithm>
#include <format>

#ifdef USE_IMGUI
#include <imgui/imgui.h>
#endif

using namespace SHEngine;

namespace {

	BufferType ToBufferType(const SlotRequest& request) {
		switch (request.type) {
		case SlotRequest::Type::CBV: return BufferType::CBV;
		case SlotRequest::Type::SRV: return BufferType::SRV;
		case SlotRequest::Type::UAV: return BufferType::UAV;
		case SlotRequest::Type::Texture: return request.writable ? BufferType::UAV : BufferType::SRV;
		}
		return BufferType::CBV;
	}

	uint32_t DivideRoundUp(uint32_t value, uint32_t divisor) {
		divisor = std::max(divisor, 1u);
		return uint32_t((uint64_t(value) + divisor - 1) / divisor);
	}

}

// ============================================================
// ピン
// ============================================================

void DispatchNode::RefreshPins() {
	pins_.clear();
	useBindlessTexture_ = false;
	useSampler_ = false;
	shaderError_.clear();
	numThreads_[0] = numThreads_[1] = numThreads_[2] = 1;

	if (shaderName.empty()) {
		shaderError_ = "シェーダーが設定されていません";
		return;
	}
	PSO::CSPSOManager* psoManager = ComputeGraphRegistry::GetPSOManager();
	const ShaderReflectionData* reflection = psoManager ? psoManager->GetReflection(shaderName) : nullptr;
	if (!reflection) {
		shaderError_ = "シェーダーを読み込めません: " + shaderName;
		return;
	}
	for (int i = 0; i < 3; ++i) {
		numThreads_[i] = std::max(reflection->threadGroupSize[i], 1u);
	}

	auto addBuffers = [&](const std::vector<ShaderBufferBinding>& bindings, BufferType bufferType) {
		for (const auto& binding : bindings) {
			if (binding.space != 0) {
				// ルートシグネチャが合わなくなるので、このノードは実行しない
				shaderError_ = std::format("space{}のレジスタ({})には対応していません", binding.space, binding.name);
				continue;
			}
			GraphPin pin;
			pin.request = SlotRequest::FromBuffer(bufferType, binding);
			pin.key = { pin.request.type, binding.registerIndex, binding.name };
			pins_.push_back(pin);
		}
		};
	addBuffers(reflection->cbvs, BufferType::CBV);
	addBuffers(reflection->srvs, BufferType::SRV);
	addBuffers(reflection->uavs, BufferType::UAV);

	for (const auto& binding : reflection->textures) {
		// 上限なしの配列 (Texture2D tex[]) はバインドレス(t8~)で参照する
		if (binding.count == 0) {
			useBindlessTexture_ = true;
			continue;
		}
		if (binding.space != 0 || binding.count != 1) {
			shaderError_ = std::format("テクスチャ配列・space指定({})には対応していません", binding.name);
			continue;
		}
		GraphPin pin;
		pin.request = SlotRequest::FromTexture(binding);
		pin.key = { pin.request.type, binding.registerIndex, binding.name };
		pins_.push_back(pin);
	}
	useSampler_ = !reflection->samplers.empty();

	if (dispatchMode == DispatchMode::ResourceCount) {
		if (const GraphPin* pin = ComputeGraph::FindPin(*this, countPin)) {
			countPin = pin->key;
		}
	}
}

// ============================================================
// 実行
// ============================================================

void DispatchNode::ComputeGroupCount(ComputeGraph& graph, const ComputeArguments& arguments, uint32_t outGroups[3], int* outClampedAxis) {
	outGroups[0] = outGroups[1] = outGroups[2] = 0;
	if (outClampedAxis) *outClampedAxis = -1;

	uint32_t threads[3] = { 0, 1, 1 };
	switch (dispatchMode) {
	case DispatchMode::Groups:
		for (int i = 0; i < 3; ++i) {
			outGroups[i] = dispatchSize[i];
		}
		break;
	case DispatchMode::Threads:
		for (int i = 0; i < 3; ++i) {
			threads[i] = dispatchSize[i];
		}
		break;
	case DispatchMode::ResourceCount:
	{
		const GraphPin* pin = ComputeGraph::FindPin(*this, countPin);
		if (GPUBuffer* buffer = graph.ResolvePin(*this, countPin, pin && pin->request.writable, arguments)) {
			threads[0] = buffer->GetNum();
		}
		break;
	}
	case DispatchMode::ArgumentCount:
		if (const uint32_t* count = arguments.FindCount(countArgument)) {
			threads[0] = *count;
		}
		break;
	}

	if (dispatchMode != DispatchMode::Groups) {
		for (int i = 0; i < 3; ++i) {
			outGroups[i] = DivideRoundUp(threads[i], numThreads_[i]);
		}
	}
	for (int i = 0; i < 3; ++i) {
		if (outGroups[i] > kMaxGroupCount) {
			// 上限を超えた分は実行されない。シェーダー側でYに分けた通し番号を扱えないことが多いので、自動では分けずに警告する
			if (outClampedAxis && *outClampedAxis < 0) *outClampedAxis = i;
			outGroups[i] = kMaxGroupCount;
		}
	}
}

void DispatchNode::Execute(GraphExecution& execution) {
	ComputeGraph& graph = execution.GetGraph();
	if (!shaderError_.empty()) {
		execution.SetStatus(*this, shaderError_);
		return;
	}

	if (!computeObject_) {
		computeObject_ = std::make_unique<ComputeObject>(graph.GetName() + "/" + std::to_string(id_));
		computeObject_->Initialize();
	}
	ComputeObject* object = computeObject_.get();
	object->ResetGPUBuffers();
	object->SetShader(shaderName);

	// ピンの割り当て(リンクがなければ既定のバッファ)
	const ComputeArguments& arguments = execution.GetArguments();
	for (const auto& pin : pins_) {
		GraphNode* source = nullptr;
		GPUBuffer* buffer = graph.ResolvePin(*this, pin.key, pin.request.writable, arguments, &source);
		if (!buffer) {
			execution.SetStatus(*this, source
				? std::format("{} ({})", source->DescribeMissingSource(), pin.request.label)
				: "未接続: " + pin.request.label);
			return;
		}
		if (!ResourceRegistry::CanBindBuffer(buffer, pin.request)) {
			execution.SetStatus(*this, "割り当てられない種類・サイズです: " + pin.request.label);
			return;
		}
		object->SetGPUBuffer(ToBufferType(pin.request), int(pin.key.registerIndex), buffer);
	}

	uint32_t groups[3];
	int clampedAxis = -1;
	ComputeGroupCount(graph, arguments, groups, &clampedAxis);
	if (groups[0] == 0 || groups[1] == 0 || groups[2] == 0) {
		// 数が0のときは実行しないだけ(エラーではない)
		execution.SetStatus(*this, "");
		return;
	}

	object->SetUseTexture(useBindlessTexture_);
	uint32_t sampler = samplerID != 0 ? samplerID : uint32_t(PSO::SamplerID::Default);
	object->SetSamplerID((useSampler_ || useBindlessTexture_) ? sampler : 0u);
	object->SetThreadGroupSize(int(groups[0]), int(groups[1]), int(groups[2]));
	object->Execute(execution.GetContext());

	if (clampedAxis >= 0) {
		// 実行はするが、上限を超えた分のスレッドは実行されていない
		static constexpr const char* kAxisName[3] = { "X", "Y", "Z" };
		execution.SetStatus(*this, std::format("{}のスレッドグループ数が上限({})を超えたため、超えた分は実行されていません (numthreads {}={})",
			kAxisName[clampedAxis], kMaxGroupCount, kAxisName[clampedAxis], numThreads_[clampedAxis]));
	} else {
		execution.SetStatus(*this, "");
	}
	execution.MarkExecuted(*this);
}

// ============================================================
// 保存
// ============================================================

void DispatchNode::Save(BinaryManager& bin) const {
	bin.Register(shaderName);
	bin.Register(enabled);
	bin.Register(uint8_t(dispatchMode));
	for (int axis = 0; axis < 3; ++axis) {
		bin.Register(dispatchSize[axis]);
	}
	bin.Register(uint8_t(countPin.type));
	bin.Register(countPin.registerIndex);
	bin.Register(countPin.name);
	bin.Register(countArgument);
	bin.Register(samplerID);
}

void DispatchNode::Load(BinaryManager& bin) {
	bin.Reverse(shaderName);
	bin.Reverse(enabled);
	uint8_t mode = 0;
	bin.Reverse(mode);
	dispatchMode = DispatchMode(mode);
	for (int axis = 0; axis < 3; ++axis) {
		bin.Reverse(dispatchSize[axis]);
	}
	uint8_t pinType = 0;
	bin.Reverse(pinType);
	countPin.type = SlotRequest::Type(pinType);
	bin.Reverse(countPin.registerIndex);
	bin.Reverse(countPin.name);
	bin.Reverse(countArgument);
	bin.Reverse(samplerID);
}

// ============================================================
// エディタ
// ============================================================

void DispatchNode::BuildView([[maybe_unused]] GraphNodeView& view, [[maybe_unused]] ComputeGraph& graph) {
#ifdef USE_IMGUI
	using namespace GraphEditor;
	view.title = shaderName.empty() ? "(シェーダー未設定)" : ShaderStem(shaderName);
	view.headerColor = enabled ? GraphColor(50, 90, 150) : GraphColor(70, 70, 70);
	view.AddExecInput();
	view.AddExecOutput();

	const ComputeArguments* arguments = PreviewArguments(graph.GetName());
	for (const auto& pin : pins_) {
		const GraphLink* link = graph.FindLink(id_, pin.key);
		std::string text = std::format("{}{} {}", PinPrefix(pin.key.type), pin.key.registerIndex, pin.key.name);
		if (pin.key.type == SlotRequest::Type::Texture) text += pin.request.writable ? " [RWTex]" : " [Tex]";
		uint32_t color = link ? GraphNodeView::kTextColor : GraphNodeView::kDimTextColor;
		// つながっていなくても既定のバッファがあれば使われる
		if (!link && arguments) {
			if (const DefaultBinding* binding = arguments->FindDefault(pin.key, pin.request.writable)) {
				const bool ok = ResourceRegistry::CanBindBuffer(binding->buffer, pin.request);
				text += "  = " + binding->label;
				color = ok ? GraphColor(150, 190, 230) : GraphNodeView::kErrorColor;
			}
		}
		view.AddInputPin(view.AddRow(text, color), pin.key, PinColor(pin.key.type));
	}
	// シェーダーから消えたレジスタにつながっているリンク
	for (const auto& link : graph.GetLinks()) {
		if (link.to == id_ && !ComputeGraph::FindPin(*this, link.pin)) {
			int row = view.AddRow(std::format("{}{} {} (消失)", PinPrefix(link.pin.type), link.pin.registerIndex, link.pin.name), GraphNodeView::kErrorColor);
			view.AddInputPin(row, link.pin, GraphNodeView::kErrorColor, true);
		}
	}
	if (useBindlessTexture_) {
		view.AddRow("Texture2D[] (バインドレス)", GraphNodeView::kDimTextColor);
	}
	const char* modeName[] = { "スレッド数", "グループ数", "要素数", "引数" };
	view.AddRow(std::format("{} / numthreads {}x{}x{}", modeName[int(dispatchMode)],
		numThreads_[0], numThreads_[1], numThreads_[2]), GraphNodeView::kInfoTextColor);
	if (!shaderError_.empty()) {
		view.AddRow(shaderError_, GraphNodeView::kErrorColor);
	} else if (!status_.empty()) {
		view.AddRow(status_, GraphNodeView::kErrorColor);
	}
#endif
}

void DispatchNode::DrawProperties([[maybe_unused]] ComputeGraph& graph) {
#ifdef USE_IMGUI
	using namespace GraphEditor;

	ImGui::TextDisabled("Shader");
	if (ImGui::Button((shaderName.empty() ? "(選択してください)" : shaderName).c_str(), ImVec2(-1.0f, 0.0f))) {
		ImGui::OpenPopup("SelectShader");
	}
	if (ImGui::BeginPopup("SelectShader")) {
		std::string selected = DrawShaderMenu();
		if (!selected.empty()) {
			shaderName = selected;
			graph.MarkEdited();
			graph.RefreshPins(*this);
		}
		ImGui::EndPopup();
	}

	if (ImGui::Checkbox("有効", &enabled)) graph.MarkEdited();
	ImGui::Text("numthreads: %u x %u x %u", numThreads_[0], numThreads_[1], numThreads_[2]);

	const char* modes[] = { "スレッド数を指定", "グループ数を指定", "リソースの要素数", "引数の数 (SetCount)" };
	int mode = int(dispatchMode);
	if (ImGui::Combo("Dispatch", &mode, modes, IM_ARRAYSIZE(modes))) {
		dispatchMode = DispatchMode(mode);
		graph.MarkEdited();
	}

	switch (dispatchMode) {
	case DispatchMode::Threads:
	case DispatchMode::Groups:
		if (ImGui::InputScalarN(dispatchMode == DispatchMode::Threads ? "Threads" : "Groups", ImGuiDataType_U32, dispatchSize, 3)) {
			graph.MarkEdited();
		}
		break;
	case DispatchMode::ResourceCount:
	{
		std::string current = std::format("{}{} {}", PinPrefix(countPin.type), countPin.registerIndex, countPin.name);
		if (ImGui::BeginCombo("ピン", countPin.name.empty() ? "(選択)" : current.c_str())) {
			for (const auto& pin : pins_) {
				std::string label = std::format("{}{} {}", PinPrefix(pin.key.type), pin.key.registerIndex, pin.key.name);
				if (ImGui::Selectable(label.c_str(), pin.key.SameRegister(countPin))) {
					countPin = pin.key;
					graph.MarkEdited();
				}
			}
			ImGui::EndCombo();
		}
		break;
	}
	case DispatchMode::ArgumentCount:
		if (InputString("数の名前", countArgument)) graph.MarkEdited();
		// コードでSetCountされている名前
		if (NameButtons(BoundCountNames(graph.GetName()), countArgument)) graph.MarkEdited();
		break;
	}

	// サンプラー(シェーダーがSamplerStateかバインドレスのテクスチャを使う場合のみ)
	if (useSampler_ || useBindlessTexture_) {
		if (ImGui::TreeNode("サンプラー")) {
			struct SamplerFlag { const char* label; PSO::SamplerID id; };
			static const SamplerFlag kFlags[] = {
				{ "Default (Repeat)", PSO::SamplerID::Default },
				{ "ClampT", PSO::SamplerID::ClampT }, { "MirrorT", PSO::SamplerID::MirrorT },
				{ "ClampS", PSO::SamplerID::ClampS }, { "MirrorS", PSO::SamplerID::MirrorS },
				{ "MagNearest", PSO::SamplerID::MagNearest }, { "MagLinear", PSO::SamplerID::MagLinear },
				{ "MinNearest", PSO::SamplerID::MinNearest }, { "MinLinear", PSO::SamplerID::MinLinear },
				{ "Point", PSO::SamplerID::Point },
				{ "MinLinearMipmapNearest", PSO::SamplerID::MinLinearMipmapNearest },
				{ "MinNearestMipmapLinear", PSO::SamplerID::MinNearestMipmapLinear },
				{ "MinLinearMipmapLinear", PSO::SamplerID::MinLinearMipmapLinear },
				{ "ClampClamp_MinMagNearest", PSO::SamplerID::ClampClamp_MinMagNearest },
			};
			for (const auto& flag : kFlags) {
				if (ImGui::CheckboxFlags(flag.label, &samplerID, uint32_t(flag.id))) {
					graph.MarkEdited();
				}
			}
			if (samplerID == 0) {
				ImGui::TextDisabled("未選択の場合はDefaultを使います");
			}
			ImGui::TreePop();
		}
	}

	// 実際に使われるグループ数(最初のComputeTriggerの引数で計算)
	if (const ComputeArguments* arguments = PreviewArguments(graph.GetName())) {
		uint32_t groups[3];
		int clampedAxis = -1;
		ComputeGroupCount(graph, *arguments, groups, &clampedAxis);
		ImGui::Text("グループ数: %u x %u x %u", groups[0], groups[1], groups[2]);
		if (clampedAxis >= 0) {
			ImGui::SameLine();
			ImGui::TextColored(ImVec4(1.0f, 0.8f, 0.2f, 1.0f), "(上限で切り詰め)");
		}
	}

	if (!shaderError_.empty()) {
		ImGui::TextColored(ImVec4(1.0f, 0.4f, 0.4f, 1.0f), "%s", shaderError_.c_str());
	} else if (!status_.empty()) {
		ImGui::TextColored(ImVec4(1.0f, 0.4f, 0.4f, 1.0f), "%s", status_.c_str());
	} else if (lastExecuteFrame_ != UINT32_MAX) {
		ImGui::TextDisabled("最終実行: frame %u", lastExecuteFrame_);
	}
#endif
}

void DispatchNode::DrawContextMenu([[maybe_unused]] ComputeGraph& graph) {
#ifdef USE_IMGUI
	if (ImGui::MenuItem("有効", nullptr, enabled)) {
		enabled = !enabled;
		graph.MarkEdited();
	}
	if (ImGui::MenuItem("再コンパイル", nullptr, false, !shaderName.empty())) {
		Recompile(graph);
	}
#endif
}

void DispatchNode::Recompile([[maybe_unused]] ComputeGraph& graph) {
#ifdef USE_IMGUI
	PSO::CSPSOManager* psoManager = ComputeGraphRegistry::GetPSOManager();
	if (!psoManager || shaderName.empty()) {
		return;
	}
	const bool succeeded = psoManager->RecompileShader(shaderName);
	// 同じシェーダーを使う他のグラフも、次の実行前にピンを作り直す
	for (auto& [name, other] : ComputeGraphRegistry::GetGraphs()) {
		other->RequestRefresh();
	}
	graph.RefreshPins(*this);
	GraphEditor::ShowMessage(succeeded
		? "再コンパイルしました: " + shaderName
		: "コンパイルに失敗しました (ログを確認してください): " + shaderName);
#endif
}
