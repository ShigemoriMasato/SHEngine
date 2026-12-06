#include "ViewportProjector.h"
#include <Camera/Camera.h>
#include <Render/Screen/Display.h>
#include <cmath>

#ifdef USE_IMGUI
#include <imgui/imgui.h>
#endif

namespace {
	/// @brief 行ベクトル v * M (w で割る)
	Vector3 TransformCoord(const Vector3& v, const Matrix4x4& m, float& outW) {
		const float x = v.x * m.m[0][0] + v.y * m.m[1][0] + v.z * m.m[2][0] + m.m[3][0];
		const float y = v.x * m.m[0][1] + v.y * m.m[1][1] + v.z * m.m[2][1] + m.m[3][1];
		const float z = v.x * m.m[0][2] + v.y * m.m[1][2] + v.z * m.m[2][2] + m.m[3][2];
		outW = v.x * m.m[0][3] + v.y * m.m[1][3] + v.z * m.m[2][3] + m.m[3][3];
		if (std::fabs(outW) < 1e-8f) {
			return { x, y, z };
		}
		return { x / outW, y / outW, z / outW };
	}

	constexpr float kMinW = 1e-4f;
}

bool ViewportProjector::Begin(const Camera* camera, SHEngine::Screen::Display* display) {
	camera_ = camera;
	drawList_ = nullptr;
	if (!camera || !display) {
		return false;
	}
	drawList_ = display->GetImGuiDrawList();
	viewProjection_ = camera->GetViewMatrix() * camera->GetProjectionMatrix();
	inverseViewProjection_ = viewProjection_.Inverse();
	pos_ = display->GetPos();
	size_ = display->GetSize();
	return drawList_ && size_.x > 0.0f && size_.y > 0.0f;
}

bool ViewportProjector::Project([[maybe_unused]] const Vector3& world, [[maybe_unused]] ImVec2& out) const {
#ifdef USE_IMGUI
	float w = 0.0f;
	const Vector3 ndc = TransformCoord(world, viewProjection_, w);
	if (w <= kMinW) {
		return false;
	}
	out.x = pos_.x + (ndc.x * 0.5f + 0.5f) * size_.x;
	out.y = pos_.y + (0.5f - ndc.y * 0.5f) * size_.y;
	return true;
#else
	return false;
#endif
}

bool ViewportProjector::Unproject([[maybe_unused]] const ImVec2& screen, [[maybe_unused]] float height, [[maybe_unused]] Vector3& out) const {
#ifdef USE_IMGUI
	if (size_.x <= 0.0f || size_.y <= 0.0f) {
		return false;
	}
	const float ndcX = (screen.x - pos_.x) / size_.x * 2.0f - 1.0f;
	const float ndcY = 1.0f - (screen.y - pos_.y) / size_.y * 2.0f;

	// 深度 0 と 1 の点を通る直線と、水平面の交点
	float w = 0.0f;
	const Vector3 a = TransformCoord({ ndcX, ndcY, 0.0f }, inverseViewProjection_, w);
	const Vector3 b = TransformCoord({ ndcX, ndcY, 1.0f }, inverseViewProjection_, w);
	const float dy = b.y - a.y;
	if (std::fabs(dy) < 1e-6f) {
		return false;
	}
	const float t = (height - a.y) / dy;
	const Vector3 point = a + (b - a) * t;

	// カメラの後ろ側の交点は使わない
	TransformCoord(point, viewProjection_, w);
	if (w <= kMinW) {
		return false;
	}
	out = point;
	return true;
#else
	return false;
#endif
}

bool ViewportProjector::IsMouseInside() const {
#ifdef USE_IMGUI
	const ImVec2 mouse = ImGui::GetMousePos();
	return mouse.x >= pos_.x && mouse.y >= pos_.y && mouse.x < pos_.x + size_.x && mouse.y < pos_.y + size_.y;
#else
	return false;
#endif
}

void ViewportProjector::PushClip() const {
#ifdef USE_IMGUI
	if (drawList_) {
		drawList_->PushClipRect(ImVec2(pos_.x, pos_.y), ImVec2(pos_.x + size_.x, pos_.y + size_.y), true);
	}
#endif
}

void ViewportProjector::PopClip() const {
#ifdef USE_IMGUI
	if (drawList_) {
		drawList_->PopClipRect();
	}
#endif
}

void ViewportProjector::AddLine([[maybe_unused]] const Vector3& a, [[maybe_unused]] const Vector3& b,
	[[maybe_unused]] unsigned int color, [[maybe_unused]] float thickness) const {
#ifdef USE_IMGUI
	if (!drawList_) {
		return;
	}
	ImVec2 pa, pb;
	if (Project(a, pa) && Project(b, pb)) {
		drawList_->AddLine(pa, pb, color, thickness);
	}
#endif
}
