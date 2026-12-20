#pragma once
#include <Assets/Model/ModelData.h>
#include <Utility/Matrix.h>
#include <cstdint>
#include <vector>

/// @brief 指定した時刻の、ボーンの姿勢を計算する。再生の進め方 (速さ・くり返し・停止) は使う側が決める
///
///   animator.Initialize(model, animation);
///   animator.SetTime(time);
///   renderer.SetPose(animator.GetPalette());				// メッシュの変形に使う
///   animator.GetNodeMatrix(capsule.node);				// ボーンに何かを付けるときに使う
///
/// @note 頂点が付いていないボーン (全体を動かすルートなど) の動きも、子へ伝わる
class SkeletonAnimator {
public:

	/// @param model 非所有。このクラスより長く生存していること
	void Initialize(const ModelData* model, const Animation& animation);

	/// @brief 時刻 [秒] の姿勢にする。範囲の外は、最初か最後の姿勢で止まる
	void SetTime(float time);

	/// @brief アニメーションの長さ [秒]
	float GetDuration() const { return animation_.duration; }

	/// @brief モデル空間でのノードの行列 (行ベクトル v * M)
	const Matrix4x4& GetNodeMatrix(uint32_t node) const { return nodeMatrices_[node]; }

	/// @brief 頂点に掛ける行列。前半はボーンごと、後半はメッシュごと (ボーンの付いていない頂点が使う)
	const std::vector<Matrix4x4>& GetPalette() const { return palette_; }

private:

	const ModelData* model_ = nullptr;
	Animation animation_{};

	// ノードと同じ並び。動かないノードは nullptr
	std::vector<const NodeAnimation*> tracks_;
	std::vector<Matrix4x4> nodeMatrices_;
	// メッシュが付いているノードの番号。なければ -1
	std::vector<int> meshNodes_;
	std::vector<Matrix4x4> palette_;
};
