#pragma once
#include <Utility/Vector.h>
#include <Utility/Quaternion.h>
#include <Utility/MatrixFactory.h>

/// @brief スケール・回転(オイラー角, ラジアン)・位置
struct Transform {
	Vector3 scale = { 1.0f, 1.0f, 1.0f };
	Vector3 rotate{};
	Vector3 position{};

	Matrix4x4 Matrix() const {
		return Matrix::MakeScaleMatrix(scale) * Matrix::MakeRotationMatrix(rotate) * Matrix::MakeTranslationMatrix(position);
	}
};

/// @brief スケール・回転(クォータニオン)・位置
struct QuaternionTransform {
	Vector3 scale = { 1.0f, 1.0f, 1.0f };
	Quaternion rotate{};
	Vector3 position{};

	Matrix4x4 Matrix() const {
		return Matrix::MakeScaleMatrix(scale) * rotate.ToMatrix() * Matrix::MakeTranslationMatrix(position);
	}
};

/// @brief 平行光源
struct DirectionalLight {
	Vector4 color = { 1.0f, 1.0f, 1.0f, 1.0f };
	Vector3 direction = { 0.0f, -1.0f, 0.0f };
	float intensity = 1.0f;
};

/// @brief 点光源
struct PointLight {
	Vector4 color;
	Vector3 position;
	float intensity;
	float radius;
	float decay;
	Vector2 padding;
};
