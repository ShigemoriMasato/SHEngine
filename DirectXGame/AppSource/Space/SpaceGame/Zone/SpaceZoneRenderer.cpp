#include "SpaceZoneRenderer.h"
#include "SpaceZoneLayout.h"
#include <Space/SpaceGame/Common/ConfigFile.h>
#include <Space/SpaceGame/Common/GameMath.h>
#include <Tool/Binary/BinaryManager.h>
#include <algorithm>
#include <cmath>
#include <imgui/imgui.h>
#include <numbers>

// ================================================================
// SpaceZoneVisualConfig
// ================================================================

void SpaceZoneVisualConfig::Save(BinaryManager& manager) const {
	manager.Register(kVersion);
	manager.Register(dotRadius);
	manager.Register(ringDotSpacing);
	manager.Register(middleRingCount);
	manager.Register(middleDotSpacing);
	manager.Register(guideDotRadius);
	manager.Register(guideDotSpacing);
	manager.Register(idleColor);
	manager.Register(candidateColor);
	manager.Register(runningColor);
	manager.Register(middleRingScale);
	manager.Register(guideColor);
}

bool SpaceZoneVisualConfig::Load(BinaryManager& manager) {
	if (!ConfigFile::ReadVersion(manager, kVersion)) {
		return false;
	}
	manager.Reverse(dotRadius);
	manager.Reverse(ringDotSpacing);
	manager.Reverse(middleRingCount);
	manager.Reverse(middleDotSpacing);
	manager.Reverse(guideDotRadius);
	manager.Reverse(guideDotSpacing);
	manager.Reverse(idleColor);
	manager.Reverse(candidateColor);
	manager.Reverse(runningColor);
	manager.Reverse(middleRingScale);
	manager.Reverse(guideColor);
	return !manager.IsFailed();
}

void SpaceZoneVisualConfig::Validate() {
	const SpaceZoneVisualConfig defaults{};
	dotRadius = ConfigFile::Sanitize(dotRadius, 0.005f, 10.0f, defaults.dotRadius);
	ringDotSpacing = ConfigFile::Sanitize(ringDotSpacing, 0.05f, 100.0f, defaults.ringDotSpacing);
	middleRingCount = ConfigFile::Sanitize(middleRingCount, 0, 32);
	middleDotSpacing = ConfigFile::Sanitize(middleDotSpacing, 0.05f, 100.0f, defaults.middleDotSpacing);
	guideDotRadius = ConfigFile::Sanitize(guideDotRadius, 0.005f, 10.0f, defaults.guideDotRadius);
	guideDotSpacing = ConfigFile::Sanitize(guideDotSpacing, 0.05f, 100.0f, defaults.guideDotSpacing);
	idleColor = ConfigFile::SanitizeColor(idleColor, defaults.idleColor);
	candidateColor = ConfigFile::SanitizeColor(candidateColor, defaults.candidateColor);
	runningColor = ConfigFile::SanitizeColor(runningColor, defaults.runningColor);
	middleRingScale = ConfigFile::SanitizeColor(middleRingScale, defaults.middleRingScale);
	guideColor = ConfigFile::SanitizeColor(guideColor, defaults.guideColor);
}

void SpaceZoneVisualConfig::DrawImGui() {
#ifdef USE_IMGUI
	ImGui::SeparatorText("Cylinder");
	ImGui::DragFloat("Dot Radius", &dotRadius, 0.001f, 0.005f, 10.0f);
	ImGui::DragFloat("Ring Dot Spacing", &ringDotSpacing, 0.01f, 0.05f, 100.0f);
	ImGui::SliderInt("Middle Ring Count", &middleRingCount, 0, 32);
	ImGui::DragFloat("Middle Dot Spacing", &middleDotSpacing, 0.01f, 0.05f, 100.0f);
	ImGui::ColorEdit4("Idle", &idleColor.x);
	ImGui::ColorEdit4("Candidate", &candidateColor.x);
	ImGui::ColorEdit4("Running", &runningColor.x);
	ImGui::ColorEdit4("Middle Ring Scale", &middleRingScale.x);

	ImGui::SeparatorText("Guide");
	ImGui::DragFloat("Guide Dot Radius", &guideDotRadius, 0.001f, 0.005f, 10.0f);
	ImGui::DragFloat("Guide Dot Spacing", &guideDotSpacing, 0.01f, 0.05f, 100.0f);
	ImGui::ColorEdit4("Guide Color", &guideColor.x);
	Validate();
#endif
}

// ================================================================
// SpaceZoneRenderer
// ================================================================

void SpaceZoneRenderer::Initialize(const ModelData* model) {
	renderer_.Initialize(model, kMaxInstanceCount);
	modelRadius_ = renderer_.GetModelRadius();
	instances_.reserve(kMaxInstanceCount);
	LoadConfig();
}

void SpaceZoneRenderer::Begin() {
	instances_.clear();
}

void SpaceZoneRenderer::AddZone(const SpaceZoneLayout& layout, ZoneLook look) {
	Vector4 color = config_.idleColor;
	switch (look) {
	case ZoneLook::Candidate:
		color = config_.candidateColor;
		break;
	case ZoneLook::Running:
		color = config_.runningColor;
		break;
	default:
		break;
	}

	const Vector3 bottom = layout.position;
	const Vector3 top = { bottom.x, bottom.y + layout.height, bottom.z };
	AddRing(bottom, layout.radius, config_.ringDotSpacing, config_.dotRadius, color);
	AddRing(top, layout.radius, config_.ringDotSpacing, config_.dotRadius, color);

	// 間のリングは薄く・まばらにする
	const Vector4 middleColor = {
		color.x * config_.middleRingScale.x,
		color.y * config_.middleRingScale.y,
		color.z * config_.middleRingScale.z,
		color.w * config_.middleRingScale.w
	};
	const int count = config_.middleRingCount;
	for (int i = 1; i <= count; ++i) {
		const float t = static_cast<float>(i) / static_cast<float>(count + 1);
		const Vector3 center = { bottom.x, bottom.y + layout.height * t, bottom.z };
		AddRing(center, layout.radius, config_.middleDotSpacing, config_.dotRadius * 0.7f, middleColor);
	}
}

void SpaceZoneRenderer::AddGuide(const Vector3& from, const Vector3& to) {
	const Vector3 diff = to - from;
	const float length = std::sqrt(GameMath::Dot(diff, diff));
	if (!std::isfinite(length) || length <= 0.0f) {
		return;
	}
	const int count = std::clamp(static_cast<int>(length / config_.guideDotSpacing), 1, kMaxDotsPerRing);
	for (int i = 0; i <= count; ++i) {
		const float t = static_cast<float>(i) / static_cast<float>(count);
		AddDot(from + diff * t, config_.guideDotRadius, config_.guideColor);
	}
}

void SpaceZoneRenderer::End() {
	renderer_.SetInstances(instances_);
}

void SpaceZoneRenderer::Draw(DCC* dcc, const Camera* camera) {
	if (instances_.empty()) {
		return;
	}
	renderer_.Draw(dcc, camera);
}

void SpaceZoneRenderer::DrawImGui() {
#ifdef USE_IMGUI
	config_.DrawImGui();
	ImGui::Text("Instances: %u / %u", static_cast<uint32_t>(instances_.size()), kMaxInstanceCount);
#endif
}

void SpaceZoneRenderer::LoadConfig() {
	ConfigFile::Load(SpaceZoneVisualConfig::kFileName, config_);
}

void SpaceZoneRenderer::SaveConfig() const {
	ConfigFile::Save(SpaceZoneVisualConfig::kFileName, config_);
}

void SpaceZoneRenderer::AddRing(const Vector3& center, float radius, float spacing, float dotScale, const Vector4& color) {
	const float circumference = 2.0f * std::numbers::pi_v<float> *radius;
	const int count = std::clamp(static_cast<int>(circumference / spacing), 8, kMaxDotsPerRing);
	for (int i = 0; i < count; ++i) {
		const float angle = 2.0f * std::numbers::pi_v<float> *static_cast<float>(i) / static_cast<float>(count);
		const Vector3 position = { center.x + std::cos(angle) * radius, center.y, center.z + std::sin(angle) * radius };
		AddDot(position, dotScale, color);
	}
}

void SpaceZoneRenderer::AddDot(const Vector3& position, float dotScale, const Vector4& color) {
	if (instances_.size() >= kMaxInstanceCount) {
		return;
	}
	ModelInstance instance;
	instance.world = GameMath::MakeWorldMatrix(dotScale / modelRadius_, Matrix4x4::Identity(), position);
	instance.color = color;
	instance.param = { 0.0f, 0.0f, 0.0f, 0.0f };
	instances_.push_back(instance);
}
