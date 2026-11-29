#include "PathPartEditor.h"
#include <Assets/Model/ModelManager.h>
#include <Assets/Texture/TextureManager.h>
#include <Render/Buffer/ResourceRegistry.h>
#include <Tool/BezierEditor/Data/BezierFrameLUT.h>
#include <Tool/Viewport/ViewportProjector.h>
#include <Utility/MatrixFactory.h>

#include <algorithm>
#include <cfloat>
#include <cmath>
#include <numbers>

#ifdef USE_IMGUI
#include <imgui/imgui.h>
#endif

namespace {
#ifdef USE_IMGUI
	constexpr float kDegToRad = std::numbers::pi_v<float> / 180.0f;

	/// @brief プレビューで描く周期部品の上限(多すぎると重いため)
	constexpr uint32_t kMaxPreviewInstances = 1000;

	/// @brief ローカル座標を曲線上へ写す
	/// @param bend true なら z を曲線上の距離として使う(曲げる)。false なら s0 のフレームで置く
	Vector3 MapToPath(const BezierFrameLUT& lut, const Vector3& local, float s0, bool bend) {
		if (bend) {
			const BezierFrame frame = lut.Sample(s0 + local.z);
			return frame.position + frame.right * local.x + frame.up * local.y;
		}
		const BezierFrame frame = lut.Sample(s0);
		return frame.position + frame.right * local.x + frame.up * local.y + frame.tangent * local.z;
	}

	/// @brief 連続部品の断面の四隅(ローカル x, y)。左上, 右上, 右下, 左下
	void CrossSectionCorners(const PathPart& part, Vector2 out[4]) {
		const float halfW = part.transform.scale.x * 0.5f;
		const float halfH = part.transform.scale.y * 0.5f;
		const float c = std::cos(part.transform.rotation.z * kDegToRad);
		const float s = std::sin(part.transform.rotation.z * kDegToRad);
		const Vector2 local[4] = { { -halfW, halfH }, { halfW, halfH }, { halfW, -halfH }, { -halfW, -halfH } };
		for (int i = 0; i < 4; ++i) {
			out[i] = {
				part.transform.offset.x + local[i].x * c - local[i].y * s,
				part.transform.offset.y + local[i].x * s + local[i].y * c,
			};
		}
	}

	constexpr ImU32 kContinuousColor = IM_COL32(80, 200, 255, 255);
	constexpr ImU32 kPeriodicColor = IM_COL32(255, 150, 80, 255);

	/// @brief 読み込み済みのファイルテクスチャの一覧(エンジン内部用は除く)
	std::vector<std::string> ListTextures(const SHEngine::TextureManager* textureManager) {
		std::vector<std::string> result;
		if (!textureManager) {
			return result;
		}
		for (const auto& [handle, texture] : textureManager->GetTextureDataList()) {
			const std::string& path = texture->GetFilePath();
			if (path.empty() || path.starts_with(".EngineResource") || texture->HasRTV() || texture->HasDSV()) {
				continue;
			}
			result.push_back(path);
		}
		std::sort(result.begin(), result.end());
		return result;
	}

	/// @brief Resource ウィンドウからテクスチャをドロップされたら、そのファイルパスを返す
	bool AcceptTextureDrop(const SHEngine::TextureManager* textureManager, std::string& outPath) {
		bool accepted = false;
		if (ImGui::BeginDragDropTarget()) {
			if (const ImGuiPayload* payload = ImGui::AcceptDragDropPayload(SHEngine::ResourceRegistry::kDragDropPayload)) {
				const auto* ref = static_cast<const SHEngine::ResourceRef*>(payload->Data);
				if (textureManager && ref->source == SHEngine::ResourceRef::Source::Texture) {
					if (const SHEngine::TextureData* texture = textureManager->GetTextureData(ref->id)) {
						if (!texture->GetFilePath().empty()) {
							outPath = texture->GetFilePath();
							accepted = true;
						}
					}
				}
			}
			ImGui::EndDragDropTarget();
		}
		return accepted;
	}

	/// @brief Model ウィンドウからモデルをドロップされたら、そのモデル名を返す
	bool AcceptModelDrop(std::string& outName) {
		bool accepted = false;
		if (ImGui::BeginDragDropTarget()) {
			if (const ImGuiPayload* payload = ImGui::AcceptDragDropPayload(SHEngine::ResourceRegistry::kModelDragDropPayload)) {
				outName.assign(static_cast<const char*>(payload->Data), static_cast<size_t>(payload->DataSize));
				accepted = true;
			}
			ImGui::EndDragDropTarget();
		}
		return accepted;
	}
#endif
}

//==============================================================
// ModelBoundsCache
//==============================================================

bool ModelBoundsCache::Get(const std::string& model, Vector3& outMin, Vector3& outMax) {
	if (model.empty() || !modelManager_) {
		return false;
	}
	auto it = cache_.find(model);
	if (it == cache_.end()) {
		Bounds bounds;
		if (const ModelData* data = modelManager_->GetModelData(model)) {
			bounds.valid = CalcModelBounds(*data, bounds.min, bounds.max);
		}
		it = cache_.emplace(model, bounds).first;
	}
	outMin = it->second.min;
	outMax = it->second.max;
	return it->second.valid;
}

//==============================================================
// PathPartEditor(共通)
//==============================================================

const PathPartEditor* PathPartEditor::Get(PathPartType type) {
	for (const PathPartEditor* editor : GetAll()) {
		if (editor->GetType() == type) {
			return editor;
		}
	}
	return nullptr;
}

const std::vector<const PathPartEditor*>& PathPartEditor::GetAll() {
	static const ContinuousPartEditor continuous;
	static const PeriodicPartEditor periodic;
	static const std::vector<const PathPartEditor*> editors = { &continuous, &periodic };
	return editors;
}

template<typename T>
bool PathPartEditor::DrawBlockHeader([[maybe_unused]] const char* label, [[maybe_unused]] T& block, [[maybe_unused]] std::optional<T>* clipboard) {
	bool pasted = false;
#ifdef USE_IMGUI
	ImGui::SeparatorText(label);
	if (!clipboard) {
		return false;
	}
	if (ImGui::IsItemHovered()) {
		ImGui::SetTooltip("右クリックでコピー・貼り付け");
	}
	if (ImGui::BeginPopupContextItem(label)) {
		if (ImGui::MenuItem("コピー")) {
			*clipboard = block;
		}
		if (ImGui::MenuItem("貼り付け", nullptr, false, clipboard->has_value())) {
			block = **clipboard;
			pasted = true;
		}
		ImGui::EndPopup();
	}
#endif
	return pasted;
}

void PathPartEditor::DrawRangeBlock([[maybe_unused]] PathPartRange& range, [[maybe_unused]] PathPartEditContext& context) {
#ifdef USE_IMGUI
	DrawBlockHeader("範囲", range, context.clipboard ? &context.clipboard->range : nullptr);
	ImGui::Checkbox("全長に追従", &range.followLength);
	ImGui::DragFloat("開始 (m)", &range.begin, 0.05f, 0.0f, FLT_MAX, "%.2f");
	ImGui::BeginDisabled(range.followLength);
	ImGui::DragFloat("終了 (m)", &range.end, 0.05f, range.begin, FLT_MAX, "%.2f");
	ImGui::EndDisabled();
	range.begin = std::max(range.begin, 0.0f);
	range.end = std::max(range.end, range.begin);

	float begin = 0.0f;
	float end = 0.0f;
	range.Resolve(context.previewLength, begin, end);
	ImGui::TextDisabled("プレビューのパスでは %.2f 〜 %.2f m", begin, end);
#endif
}

void PathPartEditor::DrawColor([[maybe_unused]] PathPartParticle& particle) {
#ifdef USE_IMGUI
	ImGui::ColorEdit4("色", &particle.color.x, ImGuiColorEditFlags_AlphaBar);
#endif
}

unsigned int PathPartEditor::PreviewColor(const PathPartPreviewContext& context, unsigned int baseColor) {
	if (context.selected) {
		return baseColor;
	}
	// 選択していない部品は半透明にする
	constexpr unsigned int kAlphaMask = 0xFF000000u;
	return (baseColor & ~kAlphaMask) | (0x70u << 24);
}

//==============================================================
// 連続
//==============================================================

void ContinuousPartEditor::InitializePart(PathPart& part) const {
	part.type = PathPartType::kContinuous;
	part.transform.scale = { 0.2f, 0.2f, 1.0f };
	part.particle.perMeter = 2000.0f;
}

void ContinuousPartEditor::DrawInspector([[maybe_unused]] PathPart& part, [[maybe_unused]] PathPartEditContext& context) const {
#ifdef USE_IMGUI
	DrawMaskBlock(part, context);

	DrawBlockHeader("断面上の位置と大きさ", part.transform, context.clipboard ? &context.clipboard->transform : nullptr);
	ImGui::DragFloat2("位置 (m)", &part.transform.offset.x, 0.005f, 0.0f, 0.0f, "%.3f");
	ImGui::SetItemTooltip("x: 右 / y: 上。(0, 0) が曲線の通る位置");
	ImGui::DragFloat2("幅・高さ (m)", &part.transform.scale.x, 0.005f, 0.001f, FLT_MAX, "%.3f");
	ImGui::DragFloat("回転 (度)", &part.transform.rotation.z, 0.5f, -180.0f, 180.0f, "%.1f");
	part.transform.scale.x = std::max(part.transform.scale.x, 0.001f);
	part.transform.scale.y = std::max(part.transform.scale.y, 0.001f);

	DrawRangeBlock(part.range, context);

	DrawBlockHeader("パーティクル", part.particle, context.clipboard ? &context.clipboard->particle : nullptr);
	ImGui::DragFloat("1m あたり", &part.particle.perMeter, 10.0f, 0.0f, FLT_MAX, "%.0f");
	part.particle.perMeter = std::max(part.particle.perMeter, 0.0f);
	DrawColor(part.particle);
	ImGui::Text("プレビューのパスで %u 個", part.GetParticleCount(context.previewLength));
#endif
}

void ContinuousPartEditor::DrawMaskBlock([[maybe_unused]] PathPart& part, [[maybe_unused]] PathPartEditContext& context) {
#ifdef USE_IMGUI
	ImGui::SeparatorText("マスク (断面の形)");

	const std::string preview = part.mask.texture.empty() ? "(なし: 断面全体)" : part.mask.texture;
	if (ImGui::BeginCombo("テクスチャ", preview.c_str())) {
		if (ImGui::Selectable("(なし: 断面全体)", part.mask.texture.empty())) {
			part.mask.texture.clear();
		}
		for (const std::string& path : ListTextures(context.textureManager)) {
			if (ImGui::Selectable(path.c_str(), path == part.mask.texture)) {
				part.mask.texture = path;
			}
		}
		ImGui::EndCombo();
	}
	std::string dropped;
	if (AcceptTextureDrop(context.textureManager, dropped)) {
		part.mask.texture = dropped;
	}
	ImGui::SetItemTooltip("Resource ウィンドウのテクスチャをドラッグしても指定できます");

	ImGui::BeginDisabled(part.mask.texture.empty());
	int channel = static_cast<int>(part.mask.channel);
	if (ImGui::Combo("チャンネル", &channel, "R\0G\0B\0A\0")) {
		part.mask.channel = static_cast<uint32_t>(std::clamp(channel, 0, 3));
	}
	ImGui::SliderFloat("しきい値", &part.mask.threshold, 0.0f, 1.0f, "%.2f");
	ImGui::Checkbox("反転", &part.mask.invert);
	ImGui::SameLine();
	ImGui::Checkbox("左右反転", &part.mask.flipX);
	ImGui::SameLine();
	ImGui::Checkbox("上下反転", &part.mask.flipY);
	ImGui::EndDisabled();

	DrawMaskPreview(part, context);
#endif
}

void ContinuousPartEditor::DrawMaskPreview([[maybe_unused]] const PathPart& part, [[maybe_unused]] PathPartEditContext& context) {
#ifdef USE_IMGUI
	// 断面の四隅と曲線の位置(原点)が入るように、表示範囲を決める
	Vector2 corners[4];
	CrossSectionCorners(part, corners);
	Vector2 boundsMin = { 0.0f, 0.0f };
	Vector2 boundsMax = { 0.0f, 0.0f };
	for (const Vector2& c : corners) {
		boundsMin = { std::min(boundsMin.x, c.x), std::min(boundsMin.y, c.y) };
		boundsMax = { std::max(boundsMax.x, c.x), std::max(boundsMax.y, c.y) };
	}
	const float rangeX = std::max(boundsMax.x - boundsMin.x, 0.001f);
	const float rangeY = std::max(boundsMax.y - boundsMin.y, 0.001f);
	const float margin = std::max(rangeX, rangeY) * 0.15f;

	const float canvasW = std::max(ImGui::GetContentRegionAvail().x, 120.0f);
	const float canvasH = 180.0f;
	const float scale = std::min((canvasW - 2.0f) / (rangeX + margin * 2.0f), (canvasH - 2.0f) / (rangeY + margin * 2.0f));

	const ImVec2 canvasMin = ImGui::GetCursorScreenPos();
	ImGui::InvisibleButton("##MaskCanvas", ImVec2(canvasW, canvasH));
	const ImVec2 canvasMax(canvasMin.x + canvasW, canvasMin.y + canvasH);
	const ImVec2 center((canvasMin.x + canvasMax.x) * 0.5f, (canvasMin.y + canvasMax.y) * 0.5f);
	const Vector2 boundsCenter = { (boundsMin.x + boundsMax.x) * 0.5f, (boundsMin.y + boundsMax.y) * 0.5f };
	auto toScreen = [&](const Vector2& p) {
		return ImVec2(center.x + (p.x - boundsCenter.x) * scale, center.y - (p.y - boundsCenter.y) * scale);
		};

	ImDrawList* drawList = ImGui::GetWindowDrawList();
	drawList->PushClipRect(canvasMin, canvasMax, true);
	drawList->AddRectFilled(canvasMin, canvasMax, IM_COL32(30, 30, 34, 255));

	const ImVec2 p[4] = { toScreen(corners[0]), toScreen(corners[1]), toScreen(corners[2]), toScreen(corners[3]) };
	const SHEngine::TextureData* texture = nullptr;
	if (!part.mask.texture.empty() && context.textureManager) {
		texture = context.textureManager->GetTextureData(part.mask.texture);
		if (texture && texture->GetFilePath() != part.mask.texture) {
			texture = nullptr;	// 見つからずエラーテクスチャが返った
		}
	}
	if (texture) {
		const float u0 = part.mask.flipX ? 1.0f : 0.0f;
		const float u1 = 1.0f - u0;
		const float v0 = part.mask.flipY ? 1.0f : 0.0f;
		const float v1 = 1.0f - v0;
		drawList->AddImageQuad(ImTextureRef(texture->GetSRVHandle().ptr), p[0], p[1], p[2], p[3],
			ImVec2(u0, v0), ImVec2(u1, v0), ImVec2(u1, v1), ImVec2(u0, v1));
	} else {
		drawList->AddQuadFilled(p[0], p[1], p[2], p[3], IM_COL32(80, 200, 255, 90));
	}
	drawList->AddQuad(p[0], p[1], p[2], p[3], kContinuousColor, 1.5f);

	// 曲線の位置(ローカル原点)と、右(赤)・上(緑)の向き
	const ImVec2 origin = toScreen({ 0.0f, 0.0f });
	const float axis = 18.0f;
	drawList->AddLine(origin, ImVec2(origin.x + axis, origin.y), IM_COL32(235, 90, 90, 255), 2.0f);
	drawList->AddLine(origin, ImVec2(origin.x, origin.y - axis), IM_COL32(90, 220, 110, 255), 2.0f);
	drawList->AddCircleFilled(origin, 3.0f, IM_COL32(255, 255, 255, 255));
	drawList->AddText(ImVec2(origin.x + 4.0f, origin.y + 2.0f), IM_COL32(255, 255, 255, 200), "曲線");

	drawList->PopClipRect();
	drawList->AddRect(canvasMin, canvasMax, IM_COL32(90, 90, 100, 255));
	ImGui::TextDisabled("幅 %.3f m × 高さ %.3f m", part.transform.scale.x, part.transform.scale.y);
#endif
}

void ContinuousPartEditor::DrawPreview([[maybe_unused]] const PathPart& part, [[maybe_unused]] const PathPartPreviewContext& context) const {
#ifdef USE_IMGUI
	if (!context.projector || !context.lut || context.lut->IsEmpty()) {
		return;
	}
	const BezierFrameLUT& lut = *context.lut;
	float begin = 0.0f;
	float end = 0.0f;
	part.range.Resolve(lut.GetLength(), begin, end);
	if (end <= begin) {
		return;
	}

	Vector2 corners[4];
	CrossSectionCorners(part, corners);
	const ImU32 color = PreviewColor(context, kContinuousColor);
	const float thickness = context.selected ? 1.8f : 1.0f;

	// 断面の四隅を曲線に沿ってなぞる
	const float length = end - begin;
	const int steps = std::clamp(static_cast<int>(length / std::max(lut.GetSpacing() * 4.0f, 0.25f)), 1, 400);
	for (const Vector2& corner : corners) {
		Vector3 prev = MapToPath(lut, { corner.x, corner.y, 0.0f }, begin, true);
		for (int i = 1; i <= steps; ++i) {
			const float s = begin + length * static_cast<float>(i) / static_cast<float>(steps);
			const Vector3 current = MapToPath(lut, { corner.x, corner.y, 0.0f }, s, true);
			context.projector->AddLine(prev, current, color, thickness);
			prev = current;
		}
	}

	// 断面を一定間隔で描く
	const float ringInterval = std::max(length / 20.0f, 1.0f);
	const int ringCount = static_cast<int>(length / ringInterval) + 1;
	for (int r = 0; r <= ringCount; ++r) {
		const float s = std::min(begin + ringInterval * static_cast<float>(r), end);
		for (int i = 0; i < 4; ++i) {
			const Vector2& a = corners[i];
			const Vector2& b = corners[(i + 1) % 4];
			context.projector->AddLine(MapToPath(lut, { a.x, a.y, 0.0f }, s, true), MapToPath(lut, { b.x, b.y, 0.0f }, s, true), color, thickness);
		}
	}
#endif
}

//==============================================================
// 周期
//==============================================================

void PeriodicPartEditor::InitializePart(PathPart& part) const {
	part.type = PathPartType::kPeriodic;
	part.periodic.interval = 1.0f;
	part.particle.perInstance = 200;
}

void PeriodicPartEditor::DrawInspector([[maybe_unused]] PathPart& part, [[maybe_unused]] PathPartEditContext& context) const {
#ifdef USE_IMGUI
	DrawModelBlock(part, context);

	ImGui::SeparatorText("並べ方");
	ImGui::DragFloat("間隔 (m)", &part.periodic.interval, 0.01f, 0.01f, FLT_MAX, "%.3f");
	ImGui::DragFloat("最初の位置 (m)", &part.periodic.startOffset, 0.01f, 0.0f, FLT_MAX, "%.3f");
	ImGui::SetItemTooltip("範囲の開始から、最初の1個までの距離");
	ImGui::Checkbox("曲線に沿って曲げる", &part.periodic.bend);
	ImGui::SetItemTooltip("オフ: 1個ごとに中心の向きで置く(枕木・柱など硬いもの)\nオン: モデルを曲線に沿って変形させる");
	part.periodic.interval = std::max(part.periodic.interval, 0.01f);
	part.periodic.startOffset = std::max(part.periodic.startOffset, 0.0f);
	ImGui::TextDisabled("プレビューのパスで %u 個", part.GetInstanceCount(context.previewLength));

	DrawBlockHeader("ローカル調整", part.transform, context.clipboard ? &context.clipboard->transform : nullptr);
	ImGui::DragFloat3("位置 (m)", &part.transform.offset.x, 0.01f, 0.0f, 0.0f, "%.3f");
	ImGui::SetItemTooltip("x: 右 / y: 上 / z: 前");
	ImGui::DragFloat3("回転 (度)", &part.transform.rotation.x, 0.5f, -360.0f, 360.0f, "%.1f");
	ImGui::DragFloat3("スケール", &part.transform.scale.x, 0.01f, 0.0f, FLT_MAX, "%.3f");

	DrawRangeBlock(part.range, context);

	DrawBlockHeader("パーティクル", part.particle, context.clipboard ? &context.clipboard->particle : nullptr);
	int perInstance = static_cast<int>(part.particle.perInstance);
	if (ImGui::DragInt("1個あたり", &perInstance, 1.0f, 0, 1000000)) {
		part.particle.perInstance = static_cast<uint32_t>(std::max(perInstance, 0));
	}
	DrawColor(part.particle);
	ImGui::Text("プレビューのパスで %u 個 × %u = %u 個", part.GetInstanceCount(context.previewLength),
		part.particle.perInstance, part.GetParticleCount(context.previewLength));
#endif
}

void PeriodicPartEditor::DrawModelBlock([[maybe_unused]] PathPart& part, [[maybe_unused]] PathPartEditContext& context) {
#ifdef USE_IMGUI
	ImGui::SeparatorText("モデル");

	const std::string preview = part.model.model.empty() ? "(なし)" : part.model.model;
	if (ImGui::BeginCombo("モデル", preview.c_str())) {
		if (ImGui::Selectable("(なし)", part.model.model.empty())) {
			part.model.model.clear();
		}
		if (context.modelNames) {
			for (const std::string& name : *context.modelNames) {
				if (ImGui::Selectable(name.c_str(), name == part.model.model)) {
					part.model.model = name;
				}
			}
		}
		ImGui::EndCombo();
	}
	std::string dropped;
	if (AcceptModelDrop(dropped)) {
		part.model.model = dropped;
	}
	ImGui::SetItemTooltip("Model ウィンドウのモデルをドラッグしても指定できます");

	Vector3 boundsMin, boundsMax;
	if (part.model.model.empty()) {
		ImGui::TextDisabled("モデルを選んでください(プレビューは 0.2m の箱)");
	} else if (context.modelBounds && context.modelBounds->Get(part.model.model, boundsMin, boundsMax)) {
		ImGui::TextDisabled("大きさ %.3f × %.3f × %.3f m", boundsMax.x - boundsMin.x, boundsMax.y - boundsMin.y, boundsMax.z - boundsMin.z);
	} else {
		ImGui::TextColored(ImVec4(1.0f, 0.5f, 0.4f, 1.0f), "モデルを読み込めません: %s", part.model.model.c_str());
	}
#endif
}

void PeriodicPartEditor::DrawPreview([[maybe_unused]] const PathPart& part, [[maybe_unused]] const PathPartPreviewContext& context) const {
#ifdef USE_IMGUI
	if (!context.projector || !context.lut || context.lut->IsEmpty()) {
		return;
	}
	const BezierFrameLUT& lut = *context.lut;

	// モデルの AABB(無ければ 0.2m の箱)の8頂点を、スケール → 回転 → 位置 の順で動かす
	Vector3 boundsMin = { -0.1f, -0.1f, -0.1f };
	Vector3 boundsMax = { 0.1f, 0.1f, 0.1f };
	if (context.modelBounds) {
		Vector3 modelMin, modelMax;
		if (context.modelBounds->Get(part.model.model, modelMin, modelMax)) {
			boundsMin = modelMin;
			boundsMax = modelMax;
		}
	}
	const Matrix4x4 rotation = Matrix::MakeRotationMatrix(part.transform.rotation * kDegToRad);
	Vector3 local[8];
	for (int i = 0; i < 8; ++i) {
		const Vector3 corner = {
			(i & 1) ? boundsMax.x : boundsMin.x,
			(i & 2) ? boundsMax.y : boundsMin.y,
			(i & 4) ? boundsMax.z : boundsMin.z,
		};
		local[i] = (corner * part.transform.scale) * rotation + part.transform.offset;
	}
	static constexpr int kEdges[12][2] = {
		{ 0, 1 }, { 2, 3 }, { 4, 5 }, { 6, 7 },
		{ 0, 2 }, { 1, 3 }, { 4, 6 }, { 5, 7 },
		{ 0, 4 }, { 1, 5 }, { 2, 6 }, { 3, 7 },
	};

	const ImU32 color = PreviewColor(context, kPeriodicColor);
	const float thickness = context.selected ? 1.8f : 1.0f;
	const uint32_t count = std::min(part.GetInstanceCount(lut.GetLength()), kMaxPreviewInstances);
	for (uint32_t i = 0; i < count; ++i) {
		const float s0 = part.GetInstancePosition(i, lut.GetLength());
		Vector3 world[8];
		for (int v = 0; v < 8; ++v) {
			world[v] = MapToPath(lut, local[v], s0, part.periodic.bend);
		}
		for (const auto& edge : kEdges) {
			context.projector->AddLine(world[edge[0]], world[edge[1]], color, thickness);
		}
	}
#endif
}
