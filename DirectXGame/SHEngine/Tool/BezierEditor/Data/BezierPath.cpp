#include "BezierPath.h"
#include <algorithm>
#include <cmath>

namespace {
	constexpr float kEpsilon = 1e-6f;

	Vector3 Lerp(const Vector3& a, const Vector3& b, float t) {
		return a + (b - a) * t;
	}
}

bool BezierControlPoint::operator==(const BezierControlPoint& other) const {
	return position == other.position && inHandle == other.inHandle && outHandle == other.outHandle &&
		roll == other.roll && handleMode == other.handleMode;
}

//==============================================================
// 評価
//==============================================================

uint32_t BezierPath::GetSegmentCount() const {
	const uint32_t count = static_cast<uint32_t>(points.size());
	if (count < 2) {
		return 0;
	}
	return closed ? count : count - 1;
}

void BezierPath::GetSegment(uint32_t segment, Vector3 out[4]) const {
	const uint32_t count = static_cast<uint32_t>(points.size());
	const BezierControlPoint& a = points[segment % count];
	const BezierControlPoint& b = points[(segment + 1) % count];
	out[0] = a.position;
	out[1] = a.position + a.outHandle;
	out[2] = b.position + b.inHandle;
	out[3] = b.position;
}

Vector3 BezierPath::Evaluate(uint32_t segment, float t) const {
	Vector3 p[4];
	GetSegment(segment, p);
	const float u = 1.0f - t;
	return p[0] * (u * u * u) + p[1] * (3.0f * u * u * t) + p[2] * (3.0f * u * t * t) + p[3] * (t * t * t);
}

Vector3 BezierPath::Derivative(uint32_t segment, float t) const {
	Vector3 p[4];
	GetSegment(segment, p);
	const float u = 1.0f - t;
	return (p[1] - p[0]) * (3.0f * u * u) + (p[2] - p[1]) * (6.0f * u * t) + (p[3] - p[2]) * (3.0f * t * t);
}

float BezierPath::EvaluateRoll(uint32_t segment, float t) const {
	const uint32_t count = static_cast<uint32_t>(points.size());
	const float a = points[segment % count].roll;
	const float b = points[(segment + 1) % count].roll;
	// 制御点の付近で傾きが急に変わらないよう smoothstep で補間する
	const float s = t * t * (3.0f - 2.0f * t);
	return a + (b - a) * s;
}

//==============================================================
// ハンドル
//==============================================================

void BezierPath::ApplyHandleConstraint(uint32_t index, bool movedOut) {
	if (index >= points.size()) {
		return;
	}
	BezierControlPoint& point = points[index];
	if (point.handleMode == BezierHandleMode::kAuto) {
		point.handleMode = BezierHandleMode::kAligned;
	}

	const Vector3& moved = movedOut ? point.outHandle : point.inHandle;
	Vector3& other = movedOut ? point.inHandle : point.outHandle;
	const float movedLength = moved.Length();

	switch (point.handleMode) {
	case BezierHandleMode::kAligned:
		if (movedLength > kEpsilon) {
			other = moved * (-other.Length() / movedLength);
		}
		break;
	case BezierHandleMode::kMirrored:
		other = -moved;
		break;
	default:
		break;
	}
}

void BezierPath::UpdateAutoHandles() {
	const uint32_t count = static_cast<uint32_t>(points.size());
	for (uint32_t i = 0; i < count; ++i) {
		BezierControlPoint& point = points[i];
		if (point.handleMode != BezierHandleMode::kAuto) {
			continue;
		}

		const bool hasPrev = closed ? count >= 2 : i > 0;
		const bool hasNext = closed ? count >= 2 : i + 1 < count;
		const Vector3 prev = hasPrev ? points[(i + count - 1) % count].position : point.position;
		const Vector3 next = hasNext ? points[(i + 1) % count].position : point.position;

		if (hasPrev && hasNext) {
			// Catmull-Rom と同じ向き。長さは前後それぞれの距離の 1/3
			const Vector3 dir = (next - prev).Normalize();
			point.inHandle = dir * (-(point.position - prev).Length() / 3.0f);
			point.outHandle = dir * ((next - point.position).Length() / 3.0f);
		} else if (hasNext) {
			point.outHandle = (next - point.position) * (1.0f / 3.0f);
			point.inHandle = -point.outHandle;
		} else if (hasPrev) {
			point.inHandle = (prev - point.position) * (1.0f / 3.0f);
			point.outHandle = -point.inHandle;
		}
	}
}

//==============================================================
// 制御点の追加
//==============================================================

uint32_t BezierPath::InsertPoint(uint32_t segment, float t) {
	const uint32_t count = static_cast<uint32_t>(points.size());
	if (segment >= GetSegmentCount()) {
		return AppendPoint();
	}

	// de Casteljau で分割する
	Vector3 p[4];
	GetSegment(segment, p);
	const Vector3 a = Lerp(p[0], p[1], t);
	const Vector3 b = Lerp(p[1], p[2], t);
	const Vector3 c = Lerp(p[2], p[3], t);
	const Vector3 d = Lerp(a, b, t);
	const Vector3 e = Lerp(b, c, t);
	const Vector3 f = Lerp(d, e, t);

	BezierControlPoint& start = points[segment];
	BezierControlPoint& end = points[(segment + 1) % count];

	BezierControlPoint inserted;
	inserted.position = f;
	inserted.inHandle = d - f;
	inserted.outHandle = e - f;
	inserted.roll = EvaluateRoll(segment, t);
	inserted.handleMode = BezierHandleMode::kAligned;

	start.outHandle = a - p[0];
	end.inHandle = c - p[3];

	const uint32_t index = segment + 1;
	points.insert(points.begin() + index, inserted);
	return index;
}

uint32_t BezierPath::AppendPoint(float length) {
	BezierControlPoint point;
	if (!points.empty()) {
		const BezierControlPoint& last = points.back();
		Vector3 dir = last.outHandle.Normalize();
		if (dir.Length() < 0.5f && points.size() >= 2) {
			dir = (last.position - points[points.size() - 2].position).Normalize();
		}
		if (dir.Length() < 0.5f) {
			dir = { 0.0f, 0.0f, 1.0f };
		}
		point.position = last.position + dir * length;
		point.inHandle = dir * (-length / 3.0f);
		point.outHandle = dir * (length / 3.0f);
		point.roll = last.roll;
		point.handleMode = last.handleMode == BezierHandleMode::kAuto ? BezierHandleMode::kAuto : BezierHandleMode::kAligned;
	} else {
		point.inHandle = { 0.0f, 0.0f, -length / 3.0f };
		point.outHandle = { 0.0f, 0.0f, length / 3.0f };
	}
	points.push_back(point);
	return static_cast<uint32_t>(points.size() - 1);
}

uint32_t BezierPath::AppendPointAt(const Vector3& position) {
	BezierControlPoint point;
	point.position = position;
	if (!points.empty()) {
		const BezierControlPoint& last = points.back();
		const Vector3 toNew = position - last.position;
		const float length = toNew.Length();
		const Vector3 dir = length > kEpsilon ? toNew * (1.0f / length) : Vector3{ 0.0f, 0.0f, 1.0f };
		point.inHandle = dir * (-length / 3.0f);
		point.outHandle = dir * (length / 3.0f);
		point.roll = last.roll;
		point.handleMode = last.handleMode == BezierHandleMode::kAuto ? BezierHandleMode::kAuto : BezierHandleMode::kAligned;
	}
	points.push_back(point);
	return static_cast<uint32_t>(points.size() - 1);
}

bool BezierPath::operator==(const BezierPath& other) const {
	return closed == other.closed && upMode == other.upMode && points == other.points;
}
