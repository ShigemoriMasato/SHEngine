// 柱を囲む細い糸の暖簾 (InteractAreaRenderer)
// 柱と同じ形に細い糸をぐるっと並べ、太い縦線と同じように回転・ねじれさせる
// 普段は見えず、プレイヤーの近くだけ浮かび上がって、割って入ると押しのけられる

#include "PillarCommon.hlsli"

// ---- 粒の数 (InteractAreaRenderer.cpp の同名の定数と合わせる) ----
static const uint kThreadCount = 120;       // 糸の本数
static const uint kPointsPerThread = 180;   // 糸 1 本の粒の数

static const float kThreadSize = 0.045f;    // 粒の大きさ
static const float kThreadAlpha = 0.7f;     // 一番近いときの濃さ
static const float kThreadNearInner = 2.0f; // プレイヤーとの距離がこれ以下なら、一番濃い
static const float kThreadNearOuter = 6.0f; // これ以上離れたら見えない

[numthreads(128, 1, 1)]
void main(uint3 DTid : SV_DispatchThreadID)
{
    uint index = DTid.x;
    if (index >= particleCount)
    {
        return;
    }

    uint localIndex = indexList[index];
    if (localIndex == 0xffffffff)
    {
        // パーティクルが足りず、確保できなかった
        return;
    }

    // ---- 糸の上の位置 ----
    uint thread = index / kPointsPerThread;
    float h = float(index % kPointsPerThread) / (kPointsPerThread - 1);
    float angle = GetLineAngle(thread * (2.0f * kPi / kThreadCount), h);
    float r = GetRadius(h);
    float y = GetHeight(h);

    // ---- 濃さ (押しのける前の位置で決める。押された糸が急に薄くならないように) ----
    float3 basePosition = float3(cos(angle) * r, y, sin(angle) * r);
    float nearness = GetNearness(basePosition, kThreadNearInner, kThreadNearOuter);
    float alpha = kThreadAlpha * nearness;

    // ---- 押しのけ (見えていない間も計算を続け、戻る途中で止まらないようにする) ----
    positions[localIndex] = ApplyPart(index, basePosition, h);
    scales[localIndex] = alpha < 0.01f ? 0.0f : kThreadSize;
    colors[localIndex] = float16_t4(nearColor.rgb, nearColor.a * alpha);
}
