// 海 ③ 海面の粒を動かす
//   - 高さは格子の水面に乗せる
//   - 水平方向は自分の速度を持ち、坂を滑り、渦に流され、物体に引きずられてから、ばねで戻る
#include "OceanCommon.hlsli"

StructuredBuffer<float3> state : register(t0);
RWStructuredBuffer<float4> motions : register(u0); // xy: 元の位置からのずれ (XZ), zw: 速度 (XZ)
RWStructuredBuffer<float4> positions : register(u1); // xyz: 位置, w: 大きさ
RWStructuredBuffer<float4> velocities : register(u2); // 描画で引き伸ばす向き
RWStructuredBuffer<float4> colors : register(u3);

[numthreads(OCEAN_THREADS, 1, 1)]
void main(uint3 DTid : SV_DispatchThreadID)
{
    uint index = DTid.x;
    if (index >= surfaceCount)
    {
        return;
    }

    uint random = Pcg(index);
    float sizeRandom = Random01(random);
    float brightRandom = Random01(random);
    float heightRandom = Random01(random);

    // ---- 元の位置: 均等に散らばる数列 (R2) で並べる ----
    // float の掛け算だと番号が大きいときに粗くなるので、整数の桁あふれを使う
    uint2 fixedPoint = index * uint2(3242174889u, 2447445414u);
    float2 base01 = float2(fixedPoint) / 4294967296.0f;
    // 海流で流し、範囲の外へ出たら反対側から戻す (縁は見えないので、飛んでも気づかれない)
    base01 = frac(base01 + currentOffset / (2.0f * areaRadius));
    float2 basePosition = center + (base01 * 2.0f - 1.0f) * areaRadius;

    float2 offset = motions[index].xy;
    float2 velocity = motions[index].zw;
    float2 xz = basePosition + offset;

    float3 s = SampleState(state, xz);
    float y = waterLevel + Swell(xz) + s.x;

    // ---- 水面の坂を滑る ----
    float right = SampleState(state, xz + float2(cellSize, 0.0f)).x;
    float left = SampleState(state, xz - float2(cellSize, 0.0f)).x;
    float front = SampleState(state, xz + float2(0.0f, cellSize)).x;
    float back = SampleState(state, xz - float2(0.0f, cellSize)).x;
    float2 slope = float2(right - left, front - back) / (2.0f * cellSize);
    velocity -= slope * surfaceSlope * deltaTime;

    // ---- 渦に流される (泡立っている所ほど激しく) ----
    float foam = saturate(s.z);
    velocity += Turbulence(float3(xz.x, 0.0f, xz.y)).xz * surfaceTurbulence * (0.3f + 2.0f * foam) * deltaTime;

    // ---- 物体に引きずられる ----
    for (uint i = 0; i < bodyCount; ++i)
    {
        BodyContact contact = ContactBody(bodies[i], float3(xz.x, y, xz.y));
        float weight = saturate(1.0f - contact.gap / max(bodyPushRange, 0.01f));
        velocity = lerp(velocity, contact.velocity.xz, 1.0f - exp(-surfaceDrag * weight * weight * deltaTime));
        // 中に入った粒は外へ出す
        offset += contact.normal.xz * max(-contact.gap, 0.0f) * (1.0f - exp(-20.0f * deltaTime));
    }

    // ---- ばねで戻る ----
    velocity -= offset * surfaceSpring * deltaTime;
    velocity *= exp(-surfaceDamping * deltaTime);
    offset += velocity * deltaTime;
    offset = clamp(offset, -8.0f, 8.0f);
    motions[index] = float4(offset, velocity);

    xz = basePosition + offset;
    // 泡立つ所は、粒を上へ散らして厚みを出す
    y += heightRandom * heightRandom * (0.08f + 0.5f * foam);

    float fade = AreaFade(xz);
    positions[index] = float4(xz.x, y, xz.y, surfaceSize * (0.6f + 0.8f * sizeRandom) * (1.0f + 0.5f * foam) * fade);
    velocities[index] = float4(velocity.x, s.y, velocity.y, 0.0f);

    // ---- 色: 谷は暗く、山は明るく、泡は白く ----
    float crest = saturate((y - waterLevel) / max(swellHeight * 1.5f, 0.1f) * 0.5f + 0.5f);
    float3 color = lerp(deepColor, crestColor, crest * crest);
    color = lerp(color, foamColor, foam * 0.85f);
    colors[index] = float4(color * (0.55f + 0.6f * brightRandom), 1.0f);
}
