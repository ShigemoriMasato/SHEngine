#include "BoneCapsule.h"
#include <Utility/Operator.h>
#include <algorithm>
#include <cmath>

namespace {

	// これより頂点が少ないボーンは、形が決まらないので使わない
	constexpr size_t kMinVertexCount = 8;
	constexpr int kAxisIterations = 48;

	float Dot(const Vector3& a, const Vector3& b) {
		return a.x * b.x + a.y * b.y + a.z * b.z;
	}

	/// @brief 点が一番長く広がっている向き (共分散行列の最大の固有ベクトルを、べき乗法で求める)
	Vector3 FindLongestAxis(const std::vector<Vector3>& points, const Vector3& center) {
		Vector3 rows[3] = {};
		for (const Vector3& p : points) {
			const Vector3 d = p - center;
			rows[0] += d * d.x;
			rows[1] += d * d.y;
			rows[2] += d * d.z;
		}
		// 軸とちょうど直交して始まらないように、半端な向きから始める
		Vector3 axis = Vector3(0.53f, 0.31f, 0.79f).Normalize();
		for (int i = 0; i < kAxisIterations; ++i) {
			const Vector3 next = Vector3(Dot(rows[0], axis), Dot(rows[1], axis), Dot(rows[2], axis)).Normalize();
			if (next.Length() <= 0.0f) {
				break;
			}
			axis = next;
		}
		return axis;
	}

}

std::vector<BoneCapsule> FitBoneCapsules(const ModelData& model, uint32_t maxCount) {
	const auto& joints = model.skeleton.joints;

	// ---- 頂点を、一番強く付いているボーンに振り分ける ----
	std::vector<std::vector<Vector3>> points(joints.size());
	for (const Mesh& mesh : model.meshes) {
		const size_t count = std::min(mesh.position.size(), mesh.vertexInfluences.size());
		for (size_t v = 0; v < count; ++v) {
			const VertexInfluence& influence = mesh.vertexInfluences[v];
			const int strongest = int(std::max_element(influence.weight, influence.weight + MAX_JOINTS_PER_VERTEX) - influence.weight);
			const uint32_t joint = influence.joint[strongest];
			if (influence.weight[strongest] > 0.0f && joint < joints.size()) {
				points[joint].push_back(mesh.position[v] * joints[joint].inverseBindMatrix);
			}
		}
	}

	// ---- カプセルを当てはめる ----
	std::vector<BoneCapsule> capsules;
	for (size_t i = 0; i < joints.size(); ++i) {
		if (points[i].size() < kMinVertexCount) {
			continue;
		}
		Vector3 center = {};
		for (const Vector3& p : points[i]) {
			center += p;
		}
		center = center / float(points[i].size());
		const Vector3 axis = FindLongestAxis(points[i], center);

		float minAlong = 0.0f;
		float maxAlong = 0.0f;
		float sumDistanceSq = 0.0f;
		for (const Vector3& p : points[i]) {
			const Vector3 d = p - center;
			const float along = Dot(d, axis);
			minAlong = std::min(minAlong, along);
			maxAlong = std::max(maxAlong, along);
			sumDistanceSq += std::max(Dot(d, d) - along * along, 0.0f);
		}

		BoneCapsule& capsule = capsules.emplace_back();
		capsule.name = joints[i].name;
		capsule.node = joints[i].nodeIndex;
		// 軸からの平均的な距離。一番遠い点に合わせると、平たいヒレが太い筒になってしまう
		capsule.radius = std::sqrt(sumDistanceSq / float(points[i].size()));
		// 両端の半球の分だけ縮める。太さより短ければ球にする
		const float middle = (minAlong + maxAlong) * 0.5f;
		const float half = std::max((maxAlong - minAlong) * 0.5f - capsule.radius, 0.0f);
		capsule.start = center + axis * (middle + half);
		capsule.end = center + axis * (middle - half);
	}

	// ---- 大きい順に残す ----
	auto volume = [](const BoneCapsule& c) {
		return c.radius * c.radius * ((c.end - c.start).Length() + c.radius * 4.0f / 3.0f);
		};
	std::stable_sort(capsules.begin(), capsules.end(),
		[&](const BoneCapsule& a, const BoneCapsule& b) { return volume(a) > volume(b); });
	if (capsules.size() > maxCount) {
		capsules.resize(maxCount);
	}
	return capsules;
}
