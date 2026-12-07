// インタラクトエリアの光の柱 (InteractAreaRenderer)
// 「何番目の粒か」と PillarConfig だけから、毎フレーム位置・大きさ・色を求める
// 前のフレームから引き継ぐのは、プレイヤーに押しのけられる動き (partStates) だけ
//
//   1. 粒の番号を「どの縦線の・どの高さの・どの粒か」に分ける
//   2. 柱の半径を高さごとに決める        (PillarCommon.hlsli の GetRadius)
//   3. 縦線の上の点を求める              (GetStrandPoint)
//   4. 細い粒なら、縦線に巻き付くようにずらす (GetHelixOffset)
//   5. 白さ・昇る光・透明度を決める
//   6. プレイヤーの近くの粒だけ色を上書きする
//   7. プレイヤーが近ければ押しのけて書き込む (PillarCommon.hlsli の ApplyPart)

#include "PillarCommon.hlsli"

// ---- 粒の数 (InteractAreaRenderer.cpp の同名の定数と合わせる) ----
static const uint kStrandCount = 7;         // 縦線の本数
static const uint kPointsPerStrand = 190;   // 縦線 1 本の点の数
static const uint kDotsPerPoint = 3;        // 1 点の粒 (0: 太い粒 / 1, 2: 細いらせん)

// ---- 見た目 ----
static const float kMainSize = 0.125f;      // 太い粒の大きさ
static const float kHelixSize = 0.036f;     // 細い粒の大きさ
static const float kHelixRadius = 0.27f;    // 細いらせんの半径
static const float kHelixPitch = 2.6f;      // 細いらせんの巻きの細かさ [rad / 高さ 1]
static const float kNearInner = 2.0f;       // プレイヤーとの距離がこれ以下なら、完全に nearColor
static const float kNearOuter = 4.5f;       // これ以上離れたら元の色

// 縦線の上の点。outward は柱の中心から外への向き
float3 GetStrandPoint(float angle, float h, float r, out float3 outward)
{
    outward = float3(cos(angle), 0.0f, sin(angle));
    return outward * r + float3(0.0f, GetHeight(h), 0.0f);
}

// 縦線に巻き付く細いらせんのずれ。時間では動かず、柱の回転に付いて回る
//   縦線に垂直な 2 方向 (outward と side) を使って、縦線のまわりに円を描く
float3 GetHelixOffset(uint helix, float angle, float h, float r, float twistPerHeight, float3 outward)
{
    // ねじれて傾いた縦線に垂直な、横向きの方向
    float slope = r * twistPerHeight;
    float3 side = normalize(float3(-sin(angle), -slope, cos(angle)));

    float q = h * height * kHelixPitch + helix * kPi;   // 2 本は半周ずらす
    float helixRadius = kHelixRadius * (1.0f - 0.6f * h);
    return (outward * cos(q) + side * sin(q)) * helixRadius;
}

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

    // ---- 1. どの縦線の・どの高さの・どの粒か ----
    uint dotIndex = index % kDotsPerPoint;
    uint pointIndex = index / kDotsPerPoint;
    uint strand = pointIndex / kPointsPerStrand;
    float h = float(pointIndex % kPointsPerStrand) / (kPointsPerStrand - 1);

    if (strand >= kStrandCount)
    {
        scales[localIndex] = 0.0f;
        partStates[index] = (PartState)0;
        return;
    }

    // ---- 2, 3. 縦線の上の点 ----
    float angle = GetLineAngle(strand * (2.0f * kPi / kStrandCount), h);
    float r = GetRadius(h);
    float3 outward;
    float3 position = GetStrandPoint(angle, h, r, outward);

    // ---- 5. 白さ・昇る光・透明度 ----
    float whiteness = saturate(white * 1.7f - h * 0.7f);        // 下から上へ白くなる
    float pulseDistance = (h - pulse) * 9.0f;
    float glow = white * exp(-pulseDistance * pulseDistance);   // 昇る光の近くだけ 1 に近づく
    float alpha = 1.0f - pow(h, 1.6f) * (0.95f - 0.6f * closing);

    float size;
    if (dotIndex == 0)
    {
        // 太い粒
        size = (kMainSize + 0.06f * glow) * (1.0f - 0.45f * h);
        alpha *= 0.75f + 0.25f * whiteness;
    }
    else
    {
        // ---- 4. 細いらせん ----
        position += GetHelixOffset(dotIndex - 1, angle, h, r, twist / height, outward);
        size = kHelixSize + 0.03f * glow;
        alpha *= 0.45f + 0.4f * whiteness;
    }

    float4 color = lerp(outsideColor, insideColor, whiteness);

    // ---- 6. プレイヤーの近くの粒を上書き (上のほうでも見えるよう、濃さも上げる) ----
    float nearness = GetNearness(position, kNearInner, kNearOuter);
    color = lerp(color, nearColor, nearness);
    alpha = lerp(alpha, 1.0f, nearness);

    // ---- 7. プレイヤーが近ければ押しのける ----
    positions[localIndex] = ApplyPart(index, position, h);
    scales[localIndex] = size;
    colors[localIndex] = float16_t4(color.rgb, color.a * alpha);
}
