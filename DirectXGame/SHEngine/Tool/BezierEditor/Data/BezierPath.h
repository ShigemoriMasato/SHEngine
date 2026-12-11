#pragma once
#include <Utility/DataStructures.h>
#include <Utility/Operator.h>
#include <cstdint>
#include <vector>

// ImGuiに依存しないベジエ曲線のデータ層。ゲーム本体(リリースビルド)からも使用する。
// 3次ベジエを制御点でつないだパス。区間 i は points[i] -> points[i + 1] (閉じている場合は最後 -> 最初も1区間)。

/// @brief 制御点のハンドルの扱い
enum class BezierHandleMode : uint32_t {
	kAligned,	// 入りと出のハンドルを一直線に保つ(長さは別々)
	kMirrored,	// 入りと出のハンドルを一直線・同じ長さに保つ
	kFree,		// それぞれ自由に動かせる(折れ曲がる)
	kAuto,		// 前後の制御点から自動で決める
	kCount,
};

/// @brief 曲線に垂直な断面の「上」の決め方
enum class BezierUpMode : uint32_t {
	kWorldUp,			// なるべくワールドの上(+Y)に合わせる。レールが水平に保たれる。真上・真下を向くと不安定
	kRotationMinimizing,// 前のフレームからねじれが最小になるように伝える(RMF)。ループやコースター向け
	kCount,
};

/// @brief ベジェ曲線の制御点
struct BezierControlPoint {
	Vector3 position = { 0.0f, 0.0f, 0.0f };
	/// @brief 入りのハンドル(position からの相対位置)
	Vector3 inHandle = { 0.0f, 0.0f, -1.0f };
	/// @brief 出のハンドル(position からの相対位置)
	Vector3 outHandle = { 0.0f, 0.0f, 1.0f };
	/// @brief 前方向を軸にした傾き(度)。正の値で右側が上がる
	float roll = 0.0f;
	BezierHandleMode handleMode = BezierHandleMode::kAligned;

	bool operator==(const BezierControlPoint& other) const;
};

/// @brief 制御点の列でできたベジェ曲線
class BezierPath {
public:

	std::vector<BezierControlPoint> points;
	/// @brief 最後の制御点から最初の制御点へもつなぐか
	bool closed = false;
	BezierUpMode upMode = BezierUpMode::kWorldUp;

	/// @brief 区間の数。制御点が2つ未満なら0
	uint32_t GetSegmentCount() const;
	/// @brief 区間の4つの制御点(始点, 始点の出ハンドル, 終点の入りハンドル, 終点)をワールド位置で取得する
	void GetSegment(uint32_t segment, Vector3 out[4]) const;

	/// @brief 区間内の位置 (t: 0〜1)
	Vector3 Evaluate(uint32_t segment, float t) const;
	/// @brief 区間内の微分 (t: 0〜1)
	Vector3 Derivative(uint32_t segment, float t) const;
	/// @brief 区間内の傾き(度)。両端の制御点の roll を補間する
	float EvaluateRoll(uint32_t segment, float t) const;

	/// @brief ハンドルを動かしたあと、モードに従って反対側のハンドルを合わせる
	/// @param movedOut 動かしたのが出のハンドルなら true
	/// @note kAuto の点は、ハンドルを動かした時点で kAligned に切り替える
	void ApplyHandleConstraint(uint32_t index, bool movedOut);
	/// @brief kAuto の制御点のハンドルを、前後の制御点から計算し直す。制御点を動かしたら呼ぶ
	void UpdateAutoHandles();

	/// @brief 区間を t で分割して、形を変えずに制御点を挿入する
	/// @return 挿入した制御点の番号
	uint32_t InsertPoint(uint32_t segment, float t);
	/// @brief 末尾に制御点を追加する。最後の点の向きに length だけ伸ばした位置に置く
	/// @return 追加した制御点の番号
	uint32_t AppendPoint(float length = 5.0f);
	/// @brief 指定位置に制御点を末尾として追加する。ハンドルは直前の点への向きで作る
	uint32_t AppendPointAt(const Vector3& position);

	bool operator==(const BezierPath& other) const;
};
