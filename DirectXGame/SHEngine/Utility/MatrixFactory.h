#pragma once
#include "Vector.h"
#include "Matrix.h"

namespace Matrix {

	Matrix4x4 MakeScaleMatrix(const Vector3& scale);

	Matrix4x4 MakeTranslationMatrix(const Vector3& pos);

	/// @brief X → Y → Z の順に回転する行列
	Matrix4x4 MakeRotationMatrix(Vector3 angle);
	Matrix4x4 MakeRotationXMatrix(float angle);
	Matrix4x4 MakeRotationYMatrix(float angle);
	Matrix4x4 MakeRotationZMatrix(float angle);

	/// @brief スケール → 回転 → 平行移動 の順に掛けた行列
	Matrix4x4 MakeAffineMatrix(const Vector3& scale, const Vector3& rotate, const Vector3& position);
	/// @brief 一様スケール * 平行移動。回転が要らないものを大量に作るとき用(行列の掛け算をしない)
	Matrix4x4 MakeScaleTranslationMatrix(float uniformScale, const Vector3& position);


	Matrix3x3 MakeTranslationMatrix(const Vector2& pos);
	Matrix3x3 MakeRotationMatrix(float angle);
	Matrix3x3 MakeScaleMatrix(const Vector2& scale);
	/// @brief スケール → 回転 → 平行移動 の順に掛けた行列
	Matrix3x3 MakeAffineMatrix(const Vector2& scale, const float angle, const Vector2 translation);

	/// @brief 転置行列
	Matrix3x3 TransMatrix(const Matrix3x3& m);
	Matrix4x4 TransMatrix(const Matrix4x4& m);


	/// @brief UV変換用の行列(スケール → Z回転 → 平行移動)
	Matrix4x4 MakeUVMatrix(Vector2 scale, float rotate, Vector2 position);

	Matrix4x4 InverseMatrix(const Matrix4x4& matrix);
	Matrix4x4 Transpose(const Matrix4x4& matrix);

	/// @brief 逆行列の転置(法線の変換に使う)
	Matrix4x4 InverseTranspose(const Matrix4x4& m);
}
