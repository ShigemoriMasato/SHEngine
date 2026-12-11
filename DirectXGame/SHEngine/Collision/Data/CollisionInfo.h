#pragma once
#include <Utility/Vector.h>

//当たり判定の形状の基底
struct ICollider {};

//円
struct Circle : public ICollider {
	Vector2 center;
	float radius;
};

//軸に沿った矩形
struct Quad : public ICollider {
	Vector2 topLeft;
	Vector2 bottomRight;
};

//扇形
struct DirCircle : public ICollider {
	Vector2 center;				//中心座標
	float radius;				//半径
	Vector2 direction;			//方向ベクトル
	float radian;				//扇の内角
};
