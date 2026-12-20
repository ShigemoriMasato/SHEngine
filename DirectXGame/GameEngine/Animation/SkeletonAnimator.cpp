#include "SkeletonAnimator.h"
#include <Utility/Operator.h>
#include <algorithm>

namespace {

	Vector3 Interpolate(const Vector3& a, const Vector3& b, float t) {
		return a + (b - a) * t;
	}

	Quaternion Interpolate(const Quaternion& a, const Quaternion& b, float t) {
		// q と -q は同じ回転なので、近い方を通る
		const float sign = a.x * b.x + a.y * b.y + a.z * b.z + a.w * b.w < 0.0f ? -1.0f : 1.0f;
		return Quaternion{
			a.x + (b.x * sign - a.x) * t,
			a.y + (b.y * sign - a.y) * t,
			a.z + (b.z * sign - a.z) * t,
			a.w + (b.w * sign - a.w) * t }.Normalize();
	}

	/// @brief 時刻の値。キーがなければ fallback
	template<typename T>
	T Sample(const AnimationCurve<T>& curve, float time, const T& fallback) {
		const auto& keys = curve.keyframes;
		if (keys.empty()) {
			return fallback;
		}
		const auto next = std::upper_bound(keys.begin(), keys.end(), time,
			[](float t, const Keyframe<T>& key) { return t < key.time; });
		if (next == keys.begin()) {
			return keys.front().value;
		}
		if (next == keys.end()) {
			return keys.back().value;
		}
		const auto previous = next - 1;
		const float length = next->time - previous->time;
		return Interpolate(previous->value, next->value, length > 0.0f ? (time - previous->time) / length : 0.0f);
	}

}

void SkeletonAnimator::Initialize(const ModelData* model, const Animation& animation) {
	model_ = model;
	animation_ = animation;

	const size_t nodeCount = model_->nodes.size();
	tracks_.assign(nodeCount, nullptr);
	nodeMatrices_.assign(nodeCount, Matrix4x4::Identity());
	for (size_t i = 0; i < nodeCount; ++i) {
		const auto it = animation_.nodeAnimations.find(model_->nodes[i].name);
		if (it != animation_.nodeAnimations.end()) {
			tracks_[i] = &it->second;
		}
	}

	// ノードが覚えているメッシュは先頭の1つだけなので、見つからないメッシュ (2つ目以降のマテリアル) は、直前のメッシュと同じノードとみなす
	meshNodes_.assign(model_->meshes.size(), -1);
	for (size_t i = 0; i < nodeCount; ++i) {
		const int mesh = model_->nodes[i].meshIndex;
		if (mesh >= 0 && size_t(mesh) < meshNodes_.size()) {
			meshNodes_[mesh] = int(i);
		}
	}
	for (size_t i = 1; i < meshNodes_.size(); ++i) {
		if (meshNodes_[i] < 0) {
			meshNodes_[i] = meshNodes_[i - 1];
		}
	}

	palette_.assign(model_->skeleton.joints.size() + model_->meshes.size(), Matrix4x4::Identity());
	SetTime(0.0f);
}

void SkeletonAnimator::SetTime(float time) {
	if (!model_) {
		return;
	}

	// nodes は親が子より前に並んでいる
	for (size_t i = 0; i < nodeMatrices_.size(); ++i) {
		const Node& node = model_->nodes[i];
		QuaternionTransform transform = node.localTransform;
		if (const NodeAnimation* track = tracks_[i]) {
			transform.position = Sample(track->position, time, transform.position);
			transform.rotate = Sample(track->rotate, time, transform.rotate);
			transform.scale = Sample(track->scale, time, transform.scale);
		}
		const Matrix4x4 local = transform.Matrix();
		nodeMatrices_[i] = node.parent >= 0 ? local * nodeMatrices_[node.parent] : local;
	}

	const auto& joints = model_->skeleton.joints;
	for (size_t i = 0; i < joints.size(); ++i) {
		palette_[i] = joints[i].inverseBindMatrix * nodeMatrices_[joints[i].nodeIndex];
	}
	for (size_t i = 0; i < meshNodes_.size(); ++i) {
		palette_[joints.size() + i] = meshNodes_[i] >= 0 ? nodeMatrices_[meshNodes_[i]] : Matrix4x4::Identity();
	}
}
