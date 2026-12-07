// インタラクト 1 回分の衝撃
//   - hitPosition の周りの粒を押し出して光らせる (固定された粒は BreakUpdate でばねのように戻る)
//   - 壁の縁から hitCount * loosenDepth の深さまでの粒を「ほぐれた」状態にして漂わせる
#include "BreakCommon.hlsli"

// 剥がれる深さのムラ (-1 ~ 1)。波長の違う波を重ねて、場所ごとになめらかに変える (ブロックで区切ると塊が残って見える)
float EdgeSwell(float3 origin)
{
    float2 p = origin.xy;
    return sin(dot(p, float2(0.45f, 0.3f))) * 0.45f
        + sin(dot(p, float2(0.17f, -0.8f)) + 2.0f) * 0.3f
        + sin(dot(p, float2(-1.1f, 1.3f)) + 4.0f) * 0.25f;
}

[numthreads(128, 1, 1)]
void main(uint3 DTid : SV_DispatchThreadID)
{
    uint index = DTid.x;
    if (index >= particleCount || index >= WallParticleCount())
    {
        return;
    }

    uint localIndex = indexList[index];
    uint state = Hash(index * 0x9E3779B9u ^ (hitCount * 0x85EBCA6Bu));

    float3 pos = positions[localIndex];
    float3 origin = WallOrigin(index);

    // ---- 衝撃 ----
    float3 toParticle = pos - hitPosition;
    float dist = length(toParticle);
    if (dist < shockRadius)
    {
        float ratio = 1.0f - dist / max(shockRadius, 1e-4f);
        float3 dir = dist > 1e-4f ? toParticle / dist : float3(0.0f, 0.0f, 1.0f);
        // 壁の奥 (プレイヤーと反対側) へ押し込む成分を混ぜる
        float pushSide = hitPosition.z <= 0.0f ? 1.0f : -1.0f;
        dir = normalize(dir + float3(0.0f, 0.0f, pushSide) * 0.6f + RandDir(state) * 0.25f);
        positions[localIndex] = pos + dir * (ratio * ratio * shockStrength);

        float flash = ratio * ratio;
        addColor[index] = addColor[index] + float16_t4(flash * 0.9f, flash * 0.6f, flash * 0.3f, 0.0f);
    }

    // ---- 縁からほぐれる ----
    if (loose[index] > 0.0f)
    {
        return;
    }
    float depth = EdgeDepth(origin) + EdgeNoise(origin) * loosenDepth * 0.1f + (Rand01(state) - 0.5f) * loosenDepth * 1.1f;
    depth += EdgeSwell(origin) * loosenDepth * 0.4f;
    if (depth < loosenDepth * hitCount)
    {
        loose[index] = 1.0f;

        // 中心から外へ + 壁の前後へ、ゆっくり剥がれていく
        float2 outward = origin.xy;
        float outwardLength = length(outward);
        outward = outwardLength > 1e-4f ? outward / outwardLength : float2(0.0f, 1.0f);
        float3 dir = normalize(float3(outward, (Rand01(state) - 0.5f) * 2.0f) + RandDir(state) * 0.5f);
        velocity[index] = dir * loosenSpeed * lerp(0.3f, 1.0f, Rand01(state));
    }
}
