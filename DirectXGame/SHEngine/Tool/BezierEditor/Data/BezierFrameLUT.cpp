#include "BezierFrameLUT.h"
#include <algorithm>
#include <cmath>
#include <numbers>

namespace {
	constexpr float kEpsilon = 1e-6f;
	// 弧長を測るときの1区間あたりの分割数
	constexpr uint32_t kSubdivision = 64;
	const Vector3 kWorldUp = { 0.0f, 1.0f, 0.0f };

	float Dot(const Vector3& a, const Vector3& b) {
		return a.x * b.x + a.y * b.y + a.z * b.z;
	}
	Vector3 Cross(const Vector3& a, const Vector3& b) {
		return { a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x };
	}
	Vector3 Lerp(const Vector3& a, const Vector3& b, float t) {
		return a + (b - a) * t;
	}

	/// @brief tangent に垂直な「右」。ワールドの上を基準にし、真上・真下を向いているときは fallback を使う
	Vector3 RightFromWorldUp(const Vector3& tangent, const Vector3& fallback) {
		Vector3 right = Cross(kWorldUp, tangent);
		if (right.Length() < 1e-3f) {
			right = fallback - tangent * Dot(fallback, tangent);
			if (right.Length() < 1e-3f) {
				// fallback も使えない場合は適当な垂直方向
				right = Cross(std::fabs(tangent.x) < 0.9f ? Vector3{ 1.0f, 0.0f, 0.0f } : Vector3{ 0.0f, 0.0f, 1.0f }, tangent);
			}
		}
		return right.Normalize();
	}

	/// @brief axis(単位ベクトル)まわりに v を angle 回す(v は axis に垂直)
	Vector3 RotateAround(const Vector3& v, const Vector3& axis, float angle) {
		return v * std::cos(angle) + Cross(axis, v) * std::sin(angle);
	}
}

void BezierFrameLUT::Clear() {
	frames_.clear();
	length_ = 0.0f;
	spacing_ = 0.0f;
	closed_ = false;
}

void BezierFrameLUT::Build(const BezierPath& path, float spacing) {
	Clear();
	closed_ = path.closed;

	const uint32_t segmentCount = path.GetSegmentCount();
	if (segmentCount == 0) {
		if (!path.points.empty()) {
			BezierFrame frame;
			frame.position = path.points.front().position;
			frames_.push_back(frame);
		}
		return;
	}

	// ---- 1. 細かく区切って累積の長さを測る(u = 区間番号 + t) ----
	const size_t sampleCount = static_cast<size_t>(segmentCount) * kSubdivision + 1;
	std::vector<float> params(sampleCount);
	std::vector<float> lengths(sampleCount);
	params[0] = 0.0f;
	lengths[0] = 0.0f;
	Vector3 prev = path.Evaluate(0, 0.0f);
	size_t index = 1;
	for (uint32_t segment = 0; segment < segmentCount; ++segment) {
		for (uint32_t k = 1; k <= kSubdivision; ++k) {
			const float t = static_cast<float>(k) / kSubdivision;
			const Vector3 p = path.Evaluate(segment, t);
			lengths[index] = lengths[index - 1] + (p - prev).Length();
			params[index] = static_cast<float>(segment) + t;
			prev = p;
			++index;
		}
	}

	const float total = lengths.back();
	if (total < kEpsilon) {
		BezierFrame frame;
		frame.position = path.points.front().position;
		frames_.push_back(frame);
		return;
	}

	// ---- 2. 等間隔の s ごとに位置と前方向を求める ----
	spacing = std::max(spacing, 0.001f);
	const uint32_t frameCount = std::clamp(static_cast<uint32_t>(std::ceil(total / spacing)) + 1, 2u, kMaxFrameCount);
	length_ = total;
	spacing_ = total / static_cast<float>(frameCount - 1);
	frames_.resize(frameCount);
	std::vector<float> rolls(frameCount);

	size_t k = 0;
	for (uint32_t j = 0; j < frameCount; ++j) {
		const float s = (j + 1 == frameCount) ? total : spacing_ * static_cast<float>(j);
		while (k + 2 < sampleCount && lengths[k + 1] < s) {
			++k;
		}
		const float range = lengths[k + 1] - lengths[k];
		const float a = range > kEpsilon ? std::clamp((s - lengths[k]) / range, 0.0f, 1.0f) : 0.0f;
		const float u = params[k] + (params[k + 1] - params[k]) * a;
		const uint32_t segment = std::min(static_cast<uint32_t>(u), segmentCount - 1);
		const float t = std::clamp(u - static_cast<float>(segment), 0.0f, 1.0f);

		frames_[j].position = path.Evaluate(segment, t);
		frames_[j].tangent = path.Derivative(segment, t);
		rolls[j] = path.EvaluateRoll(segment, t) * (std::numbers::pi_v<float> / 180.0f);
	}

	// ハンドルの長さが 0 の端点などで微分が 0 になる場合は、前後の位置の差から前方向を求める
	for (uint32_t j = 0; j < frameCount; ++j) {
		Vector3& tangent = frames_[j].tangent;
		if (tangent.Length() > kEpsilon) {
			tangent = tangent.Normalize();
			continue;
		}
		const uint32_t before = j > 0 ? j - 1 : j;
		const uint32_t after = j + 1 < frameCount ? j + 1 : j;
		tangent = (frames_[after].position - frames_[before].position).Normalize();
		if (tangent.Length() < 0.5f) {
			tangent = { 0.0f, 0.0f, 1.0f };
		}
	}

	// ---- 3. 上と右を決める ----
	frames_[0].right = RightFromWorldUp(frames_[0].tangent, { 1.0f, 0.0f, 0.0f });
	frames_[0].up = Cross(frames_[0].tangent, frames_[0].right);

	if (path.upMode == BezierUpMode::kWorldUp) {
		for (uint32_t j = 1; j < frameCount; ++j) {
			BezierFrame& frame = frames_[j];
			frame.right = RightFromWorldUp(frame.tangent, frames_[j - 1].right);
			frame.up = Cross(frame.tangent, frame.right);
		}
	} else {
		// 回転最小化フレーム(Double Reflection 法)
		for (uint32_t j = 1; j < frameCount; ++j) {
			const BezierFrame& before = frames_[j - 1];
			BezierFrame& frame = frames_[j];

			const Vector3 v1 = frame.position - before.position;
			const float c1 = Dot(v1, v1);
			Vector3 right = before.right;
			if (c1 > kEpsilon * kEpsilon) {
				const Vector3 rightL = before.right - v1 * (2.0f / c1 * Dot(v1, before.right));
				const Vector3 tangentL = before.tangent - v1 * (2.0f / c1 * Dot(v1, before.tangent));
				const Vector3 v2 = frame.tangent - tangentL;
				const float c2 = Dot(v2, v2);
				right = c2 > kEpsilon * kEpsilon ? rightL - v2 * (2.0f / c2 * Dot(v2, rightL)) : rightL;
			}
			// 誤差で前方向と垂直でなくなるのを防ぐ
			right = right - frame.tangent * Dot(right, frame.tangent);
			frame.right = right.Length() > kEpsilon ? right.Normalize() : RightFromWorldUp(frame.tangent, before.right);
			frame.up = Cross(frame.tangent, frame.right);
		}

		// 閉じたパスでは、一周したときのねじれの差を全体に少しずつ分配して継ぎ目をなくす
		if (closed_) {
			const BezierFrame& first = frames_.front();
			const BezierFrame& last = frames_.back();
			const float angle = std::atan2(Dot(Cross(last.right, first.right), first.tangent), Dot(last.right, first.right));
			for (uint32_t j = 1; j < frameCount; ++j) {
				BezierFrame& frame = frames_[j];
				const float rate = static_cast<float>(j) / static_cast<float>(frameCount - 1);
				frame.right = RotateAround(frame.right, frame.tangent, angle * rate).Normalize();
				frame.up = Cross(frame.tangent, frame.right);
			}
		}
	}

	// ---- 4. 傾き(roll)。前方向を軸に回す。正の値で右側が上がる ----
	for (uint32_t j = 0; j < frameCount; ++j) {
		if (rolls[j] == 0.0f) {
			continue;
		}
		BezierFrame& frame = frames_[j];
		const float c = std::cos(rolls[j]);
		const float s = std::sin(rolls[j]);
		const Vector3 right = frame.right * c + frame.up * s;
		const Vector3 up = frame.up * c - frame.right * s;
		frame.right = right;
		frame.up = up;
	}
}

BezierFrame BezierFrameLUT::Sample(float s) const {
	if (frames_.empty()) {
		return {};
	}
	if (frames_.size() == 1 || spacing_ <= 0.0f) {
		return frames_.front();
	}

	if (closed_) {
		s = std::fmod(s, length_);
		if (s < 0.0f) {
			s += length_;
		}
	} else {
		s = std::clamp(s, 0.0f, length_);
	}

	const float f = s / spacing_;
	const uint32_t i = std::min(static_cast<uint32_t>(f), static_cast<uint32_t>(frames_.size() - 2));
	const float a = std::clamp(f - static_cast<float>(i), 0.0f, 1.0f);
	const BezierFrame& f0 = frames_[i];
	const BezierFrame& f1 = frames_[i + 1];

	BezierFrame result;
	result.position = Lerp(f0.position, f1.position, a);
	result.tangent = Lerp(f0.tangent, f1.tangent, a).Normalize();
	result.up = Lerp(f0.up, f1.up, a).Normalize();
	result.right = Lerp(f0.right, f1.right, a).Normalize();
	return result;
}

Matrix4x4 BezierFrameLUT::ToMatrix(const BezierFrame& frame) {
	Matrix4x4 m = Matrix4x4::Identity();
	m.m[0][0] = frame.right.x;    m.m[0][1] = frame.right.y;    m.m[0][2] = frame.right.z;
	m.m[1][0] = frame.up.x;       m.m[1][1] = frame.up.y;       m.m[1][2] = frame.up.z;
	m.m[2][0] = frame.tangent.x;  m.m[2][1] = frame.tangent.y;  m.m[2][2] = frame.tangent.z;
	m.m[3][0] = frame.position.x; m.m[3][1] = frame.position.y; m.m[3][2] = frame.position.z;
	return m;
}
