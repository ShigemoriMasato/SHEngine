#include "AreaShape.h"
#include <Tool/Binary/ConfigFile.h>
#include <Utility/MyMath.h>
#include <Tool/Binary/BinaryManager.h>
#include <algorithm>
#include <cmath>
#include <numbers>
#include <imgui/imgui.h>

namespace {
	constexpr float kMinSize = 0.05f;
	constexpr float kMaxSize = 1.0e5f;
	constexpr float kMaxCoord = 1.0e6f;
	// 中心がちょうど一致したときなどに、押し出し方向が決まらないとみなす長さ
	constexpr float kEpsilonSq = 1.0e-8f;
	// 円を線分で表すときの分割数
	constexpr int kRingSegments = 48;

	constexpr float kPi = std::numbers::pi_v<float>;
	constexpr float kRadToDeg = 180.0f / kPi;
	constexpr float kDegToRad = kPi / 180.0f;

	/// @brief 軸平行な矩形(中心0, 半分の大きさ halfExtent)の内側へ円を戻す
	Vector2 ClampInsideRect(const Vector2& p, float r, const Vector2& halfExtent) {
		// 範囲が円より小さい軸は中央に固定する
		auto clampAxis = [r](float value, float half) {
			const float limit = half - r;
			return limit < 0.0f ? 0.0f : std::clamp(value, -limit, limit);
		};
		return { clampAxis(p.x, halfExtent.x), clampAxis(p.y, halfExtent.y) };
	}

	/// @brief 軸平行な矩形(中心0, 半分の大きさ halfExtent)の外側へ円を押し出す
	Vector2 PushOutsideRect(const Vector2& p, float r, const Vector2& halfExtent) {
		// 矩形上の最近接点
		const Vector2 q = { std::clamp(p.x, -halfExtent.x, halfExtent.x), std::clamp(p.y, -halfExtent.y, halfExtent.y) };
		const Vector2 d = p - q;
		const float distanceSq = MyMath::dot(d, d);
		if (distanceSq >= r * r) {
			return p;
		}
		if (distanceSq > kEpsilonSq) {
			// 中心が矩形の外: 最近接点から r 離す(角では丸く押し出される)
			return q + d * (r / std::sqrt(distanceSq));
		}

		// 中心が矩形の中にめり込んでいる: 一番浅い辺から押し出す
		const float penetration[4] = { p.x + halfExtent.x, halfExtent.x - p.x, p.y + halfExtent.y, halfExtent.y - p.y };
		Vector2 result = p;
		switch (std::min_element(penetration, penetration + 4) - penetration) {
		case 0: result.x = -halfExtent.x - r; break;
		case 1: result.x = halfExtent.x + r; break;
		case 2: result.y = -halfExtent.y - r; break;
		default: result.y = halfExtent.y + r; break;
		}
		return result;
	}

	/// @brief 角度を -π～π に収める
	float WrapAngle(float angle) {
		return std::remainder(angle, 2.0f * kPi);
	}
}

// ================================================================
// AreaShape
// ================================================================

float AreaShape::Distance(const Vector3& p) const {
	// ClampInside は半径 0 なら一番近い内側の点を返す
	const Vector3 d = ClampInside(p, 0.0f) - p;
	const float distanceSq = MyMath::dot(d, d);
	// 回転した箱では内側の点でも座標変換の誤差が残るので、ごく小さい距離は 0 とみなす
	return distanceSq < kEpsilonSq ? 0.0f : std::sqrt(distanceSq);
}

// ================================================================
// YRangeShape
// ================================================================

Vector3 YRangeShape::ClampInside(const Vector3& p, float r) const {
	const Vector2 xz = ClampInsideXZ({ p.x, p.z }, r);
	// 範囲が球より薄ければ中央に固定する
	const float lo = bottomY_ + r;
	const float hi = topY_ - r;
	const float y = lo > hi ? (lo + hi) * 0.5f : std::clamp(p.y, lo, hi);
	return { xz.x, y, xz.y };
}

Vector3 YRangeShape::PushOutside(const Vector3& p, float r) const {
	// Yの区間が重なっていなければ当たっていない
	if (p.y - r >= topY_ || p.y + r <= bottomY_) {
		return p;
	}
	const Vector2 xz = PushOutsideXZ({ p.x, p.z }, r);
	return { xz.x, p.y, xz.y };
}

void YRangeShape::Save(BinaryManager& manager) const {
	manager.Register(center_);
	manager.Register(bottomY_);
	manager.Register(topY_);
}

bool YRangeShape::Load(BinaryManager& manager) {
	manager.Reverse(center_);
	manager.Reverse(bottomY_);
	manager.Reverse(topY_);
	return !manager.IsFailed();
}

void YRangeShape::Validate() {
	center_ = ConfigFile::Sanitize(center_, { 0.0f, 0.0f });
	center_.x = std::clamp(center_.x, -kMaxCoord, kMaxCoord);
	center_.y = std::clamp(center_.y, -kMaxCoord, kMaxCoord);
	bottomY_ = ConfigFile::Sanitize(bottomY_, -kMaxCoord, kMaxCoord, 0.0f);
	topY_ = ConfigFile::Sanitize(topY_, -kMaxCoord, kMaxCoord, bottomY_ + 2.0f);
	SnapEdgesY();
}

bool YRangeShape::DrawImGui() {
	bool changed = false;
#ifdef USE_IMGUI
	changed |= ImGui::DragFloat2("Center (XZ)", &center_.x, 0.1f);

	// Yはドラッグ量を丸め単位にして、常に kYSnap の倍数で動く
	bool changedY = false;
	changedY |= ImGui::DragFloat("Bottom Y", &bottomY_, kYSnap, -kMaxCoord, kMaxCoord, "%.2f");
	changedY |= ImGui::DragFloat("Top Y", &topY_, kYSnap, -kMaxCoord, kMaxCoord, "%.2f");
	if (changedY) {
		SnapEdgesY();
		changed = true;
	}
	ImGui::TextDisabled("Y snap: %.2f", kYSnap);
#endif
	return changed;
}

Vector3 YRangeShape::GetPivot() const {
	return { center_.x, (bottomY_ + topY_) * 0.5f, center_.y };
}

void YRangeShape::SetPivot(const Vector3& pivot) {
	const float halfHeight = (topY_ - bottomY_) * 0.5f;
	center_ = { pivot.x, pivot.z };
	bottomY_ = pivot.y - halfHeight;
	topY_ = pivot.y + halfHeight;
	SnapMoveY();
}

float YRangeShape::SnapY(float y) {
	return std::round(y / kYSnap) * kYSnap;
}

void YRangeShape::SnapEdgesY() {
	if (topY_ < bottomY_) {
		std::swap(topY_, bottomY_);
	}
	bottomY_ = SnapY(bottomY_);
	topY_ = SnapY(topY_);
	// 厚み0にならないようにする
	if (topY_ - bottomY_ < kYSnap) {
		topY_ = bottomY_ + kYSnap;
	}
}

void YRangeShape::SnapMoveY() {
	const float height = std::max(SnapY(topY_ - bottomY_), kYSnap);
	bottomY_ = SnapY(bottomY_);
	topY_ = bottomY_ + height;
}

// ================================================================
// CylinderShape
// ================================================================

CylinderShape::CylinderShape(const Vector3& bottomCenter, float radius, float height) {
	center_ = { bottomCenter.x, bottomCenter.z };
	bottomY_ = bottomCenter.y;
	topY_ = bottomCenter.y + height;
	radius_ = radius;
	CylinderShape::Validate();
}

void CylinderShape::Save(BinaryManager& manager) const {
	YRangeShape::Save(manager);
	manager.Register(radius_);
}

bool CylinderShape::Load(BinaryManager& manager) {
	if (!YRangeShape::Load(manager)) {
		return false;
	}
	manager.Reverse(radius_);
	return !manager.IsFailed();
}

void CylinderShape::Validate() {
	YRangeShape::Validate();
	radius_ = ConfigFile::Sanitize(radius_, kMinSize, kMaxSize, 1.0f);
}

bool CylinderShape::DrawImGui() {
	bool changed = YRangeShape::DrawImGui();
#ifdef USE_IMGUI
	changed |= ImGui::DragFloat("Radius", &radius_, 0.05f, kMinSize, kMaxSize);
#endif
	return changed;
}

void CylinderShape::CollectLines(std::vector<AreaLine>& out) const {
	auto point = [this](float angle, float y) {
		return Vector3{ center_.x + std::cos(angle) * radius_, y, center_.y + std::sin(angle) * radius_ };
	};
	// 上下のリング
	for (int i = 0; i < kRingSegments; ++i) {
		const float a0 = 2.0f * kPi * static_cast<float>(i) / static_cast<float>(kRingSegments);
		const float a1 = 2.0f * kPi * static_cast<float>(i + 1) / static_cast<float>(kRingSegments);
		out.push_back({ point(a0, bottomY_), point(a1, bottomY_) });
		out.push_back({ point(a0, topY_), point(a1, topY_) });
	}
	// 縦の線を4本
	for (int i = 0; i < 4; ++i) {
		const float angle = kPi * 0.5f * static_cast<float>(i);
		out.push_back({ point(angle, bottomY_), point(angle, topY_) });
	}
}

Vector2 CylinderShape::ClampInsideXZ(const Vector2& p, float r) const {
	const Vector2 d = p - center_;
	const float maxDistance = std::max(radius_ - r, 0.0f);
	const float distanceSq = MyMath::dot(d, d);
	if (distanceSq <= maxDistance * maxDistance) {
		return p;
	}
	return center_ + d * (maxDistance / std::sqrt(distanceSq));
}

Vector2 CylinderShape::PushOutsideXZ(const Vector2& p, float r) const {
	Vector2 d = p - center_;
	float distanceSq = MyMath::dot(d, d);
	const float minDistance = radius_ + r;
	if (distanceSq >= minDistance * minDistance) {
		return p;
	}
	if (distanceSq < kEpsilonSq) {
		// 中心が完全に一致したときは +X へ押し出す
		d = { 1.0f, 0.0f };
		distanceSq = 1.0f;
	}
	return center_ + d * (minDistance / std::sqrt(distanceSq));
}

// ================================================================
// BoxShape
// ================================================================

void BoxShape::Save(BinaryManager& manager) const {
	YRangeShape::Save(manager);
	manager.Register(halfExtent_);
	manager.Register(yaw_);
}

bool BoxShape::Load(BinaryManager& manager) {
	if (!YRangeShape::Load(manager)) {
		return false;
	}
	manager.Reverse(halfExtent_);
	manager.Reverse(yaw_);
	return !manager.IsFailed();
}

void BoxShape::Validate() {
	YRangeShape::Validate();
	halfExtent_.x = ConfigFile::Sanitize(halfExtent_.x, kMinSize, kMaxSize, 1.0f);
	halfExtent_.y = ConfigFile::Sanitize(halfExtent_.y, kMinSize, kMaxSize, 1.0f);
	yaw_ = std::isfinite(yaw_) ? WrapAngle(yaw_) : 0.0f;
}

bool BoxShape::DrawImGui() {
	bool changed = YRangeShape::DrawImGui();
#ifdef USE_IMGUI
	changed |= ImGui::DragFloat2("Half Extent (local XZ)", &halfExtent_.x, 0.05f, kMinSize, kMaxSize);
	// 表示は度、内部はラジアン
	float yawDegrees = yaw_ * kRadToDeg;
	if (ImGui::DragFloat("Yaw (deg)", &yawDegrees, 0.5f, -180.0f, 180.0f, "%.1f")) {
		SetYaw(yawDegrees * kDegToRad);
		changed = true;
	}
#endif
	return changed;
}

void BoxShape::CollectLines(std::vector<AreaLine>& out) const {
	const Vector2 corners[4] = {
		ToWorld({ -halfExtent_.x, -halfExtent_.y }),
		ToWorld({ halfExtent_.x, -halfExtent_.y }),
		ToWorld({ halfExtent_.x, halfExtent_.y }),
		ToWorld({ -halfExtent_.x, halfExtent_.y }),
	};
	for (int i = 0; i < 4; ++i) {
		const Vector2& a = corners[i];
		const Vector2& b = corners[(i + 1) % 4];
		out.push_back({ { a.x, bottomY_, a.y }, { b.x, bottomY_, b.y } });
		out.push_back({ { a.x, topY_, a.y }, { b.x, topY_, b.y } });
		out.push_back({ { a.x, bottomY_, a.y }, { a.x, topY_, a.y } });
	}
}

void BoxShape::SetYaw(float yaw) {
	yaw_ = std::isfinite(yaw) ? WrapAngle(yaw) : 0.0f;
}

Vector2 BoxShape::ClampInsideXZ(const Vector2& p, float r) const {
	return ToWorld(ClampInsideRect(ToLocal(p), r, halfExtent_));
}

Vector2 BoxShape::PushOutsideXZ(const Vector2& p, float r) const {
	return ToWorld(PushOutsideRect(ToLocal(p), r, halfExtent_));
}

Vector2 BoxShape::GetAxisX() const {
	// Matrix::MakeRotationYMatrix(yaw) の1行目(x, z)と同じ向き
	return { std::cos(yaw_), -std::sin(yaw_) };
}

Vector2 BoxShape::GetAxisZ() const {
	// Matrix::MakeRotationYMatrix(yaw) の3行目(x, z)と同じ向き
	return { std::sin(yaw_), std::cos(yaw_) };
}

Vector2 BoxShape::ToLocal(const Vector2& p) const {
	const Vector2 d = p - center_;
	return { MyMath::dot(d, GetAxisX()), MyMath::dot(d, GetAxisZ()) };
}

Vector2 BoxShape::ToWorld(const Vector2& local) const {
	return center_ + GetAxisX() * local.x + GetAxisZ() * local.y;
}

// ================================================================
// AreaShapeFactory
// ================================================================

namespace {
	struct ShapeEntry {
		const char* typeName;
		std::unique_ptr<AreaShape>(*create)();
	};

	// 形状を増やすときはここに1行足す
	const ShapeEntry kShapeEntries[] = {
		{ BoxShape::kTypeName, []() -> std::unique_ptr<AreaShape> { return std::make_unique<BoxShape>(); } },
		{ CylinderShape::kTypeName, []() -> std::unique_ptr<AreaShape> { return std::make_unique<CylinderShape>(); } },
	};
}

const std::vector<const char*>& AreaShapeFactory::GetTypeNames() {
	static const std::vector<const char*> names = []() {
		std::vector<const char*> result;
		for (const ShapeEntry& entry : kShapeEntries) {
			result.push_back(entry.typeName);
		}
		return result;
	}();
	return names;
}

std::unique_ptr<AreaShape> AreaShapeFactory::Create(std::string_view typeName) {
	for (const ShapeEntry& entry : kShapeEntries) {
		if (typeName == entry.typeName) {
			return entry.create();
		}
	}
	return nullptr;
}
