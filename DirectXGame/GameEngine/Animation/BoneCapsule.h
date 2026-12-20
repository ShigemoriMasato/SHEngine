#pragma once
#include <Assets/Model/ModelData.h>
#include <Utility/Vector.h>
#include <cstdint>
#include <string>
#include <vector>

/// @brief ボーンに付いた頂点を囲むカプセル。位置はボーンの空間で持つので、ノードの行列を掛ければ今の位置になる
struct BoneCapsule {
	std::string name;		// ボーンの名前
	uint32_t node = 0;		// ModelData::nodes の番号
	Vector3 start;
	Vector3 end;
	float radius = 0.0f;
};

/// @brief モデルの頂点から、ボーンごとのカプセルを自動で作る。
/// 頂点は一番強く付いているボーンに振り分け、一番長く広がっている向きをカプセルの軸にする。
/// 先端のボーン (尾ビレなど) は次のボーンがなく長さが分からないため、ボーン同士をつなぐのではなく頂点から求めている
/// @param maxCount 多いときは、体積の大きい順にこの数だけ残す
/// @return 体積の大きい順。頂点が付いていないボーンの分は作らない
std::vector<BoneCapsule> FitBoneCapsules(const ModelData& model, uint32_t maxCount);
