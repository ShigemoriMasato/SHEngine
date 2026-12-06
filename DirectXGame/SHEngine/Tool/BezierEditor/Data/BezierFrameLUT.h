#pragma once
#include "BezierPath.h"
#include <Utility/Matrix.h>
#include <cstdint>
#include <vector>

/// @brief 曲線上の1点のフレーム(位置と、前・上・右の向き)
/// @note HLSL の StructuredBuffer<BezierFrame> { float3 position; float3 tangent; float3 up; float3 right; } と同じ並び(48 byte)
struct BezierFrame {
	Vector3 position = { 0.0f, 0.0f, 0.0f };
	/// @brief 前(曲線の進む向き)
	Vector3 tangent = { 0.0f, 0.0f, 1.0f };
	Vector3 up = { 0.0f, 1.0f, 0.0f };
	Vector3 right = { 1.0f, 0.0f, 0.0f };
};
static_assert(sizeof(BezierFrame) == 48, "BezierFrame は HLSL 側と同じ 48 byte にする");

/// @brief 弧長(曲線に沿った距離 s)で等間隔に並べたフレームの表。
/// 制御点が変わったときに Build し直し、あとは Sample(s) で引くだけにする。GPU へはフレームの配列をそのまま送る。
///
/// ローカル座標 (x: 右, y: 上, z: 前) を曲線に沿わせるには
///   s = 区間の開始 + z,  world = frame.position + frame.right * x + frame.up * y
/// (ToMatrix(frame) を (x, y, 0, 1) にかけても同じ)
class BezierFrameLUT {
public:

	/// @brief フレーム数の上限(全長 / 間隔 がこれを超える場合は間隔を広げる)
	static constexpr uint32_t kMaxFrameCount = 65536;

	/// @param spacing フレームの間隔[m]。実際の間隔は全長を割り切れるように少し調整される
	void Build(const BezierPath& path, float spacing = 0.05f);
	void Clear();

	/// @brief 距離 s のフレーム。閉じたパスなら s は全長でループし、開いたパスなら両端で止まる
	BezierFrame Sample(float s) const;

	/// @brief フレームを行列にする(行ベクトル: v * M。行が right, up, tangent, position)
	static Matrix4x4 ToMatrix(const BezierFrame& frame);

	bool IsEmpty() const { return frames_.empty(); }
	float GetLength() const { return length_; }
	/// @brief 実際のフレームの間隔[m]
	float GetSpacing() const { return spacing_; }
	bool IsClosed() const { return closed_; }
	const std::vector<BezierFrame>& GetFrames() const { return frames_; }

private:

	std::vector<BezierFrame> frames_;
	float length_ = 0.0f;
	float spacing_ = 0.0f;
	bool closed_ = false;
};
