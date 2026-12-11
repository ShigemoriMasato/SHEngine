#pragma once
#include <cstdint>
#include <vector>
#include "Quaternion.h"
#include "Matrix.h"
#include "Vector.h"
#include "Operator.h"

namespace MyMath {

	/// @brief [min, max] の範囲に収まるまで、範囲の幅ずつ足し引きする
	float Repeat(float value, float max, float min = 0.0f);

	/// @brief xyz を取り出す / w を付けて Vector4 にする
	Vector3 ConvertVector(const Vector4& v);
	Vector4 ConvertVector(const Vector3& v, float w);

	/// @brief コタンジェント
	float cot(float radian);

	Vector3 Normalize(Vector3 vec);
	/// @brief ゼロ・非有限ベクトルを除外して正規化する。失敗時はoutを変更せずfalse
	bool TryNormalize(const Vector2& vec, Vector2& out);
	bool TryNormalize(const Vector3& vec, Vector3& out);

	Vector3 cross(const Vector3& a, const Vector3& b);
	float dot(const Vector2& a, const Vector2& b);
	float dot(const Vector3& a, const Vector3& b);
	float Length(const Vector3& vec);

	std::vector<Vector3> GetSplinePoints(const std::vector<Vector3>& controlPoints, int segment);
	std::vector<Vector2> GetSplinePoints(const std::vector<Vector2>& controlPoints, int segment);
	std::vector<Vector3> GetCatmullPoints(const std::vector<Vector3>& points, int segmentsPerCurve);
	Vector3 GetCatmullPoint(const std::vector<Vector3>& points, float t);
	Vector2 GetSplinePoint(const std::vector<Vector2>& controlPoints, float t);
	/// @brief 2つのベクトルのなす角(ラジアン)。どちらかが長さ0なら π
	float CalculateAngle(const Vector3& a, const Vector3& b);

}
