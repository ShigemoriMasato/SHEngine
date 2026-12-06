// 完全に破壊したときに、全ての粒を吹き飛ばす
#include "BreakCommon.hlsli"

[numthreads(128, 1, 1)]
void main(uint3 DTid : SV_DispatchThreadID)
{
    uint index = DTid.x;
    if (index >= particleCount)
    {
        return;
    }

    uint localIndex = indexList[index];
    uint state = Hash(index * 0x27D4EB2Fu ^ 0x165667B1u);

    float3 pos = positions[localIndex];
    float3 toParticle = pos - hitPosition;
    float dist = length(toParticle);
    float3 away = dist > 1e-4f ? toParticle / dist : float3(0.0f, 0.0f, 1.0f);

    // 近い粒ほど強く、壁の奥へ向かって爆ぜる
    float pushSide = hitPosition.z <= 0.0f ? 1.0f : -1.0f;
    float closeness = saturate(1.0f - dist / max(shockRadius * 4.0f, 1e-4f));
    float3 dir = normalize(away + float3(0.0f, 0.0f, pushSide) * (0.5f + closeness) + RandDir(state) * 0.6f);
    float speed = explodeStrength * lerp(0.4f, 1.2f, Rand01(state)) * (0.6f + closeness);

    velocity[index] = dir * speed;
    loose[index] = 1.0f;

    float flash = 0.4f + closeness * 0.6f;
    addColor[index] = addColor[index] + float16_t4(flash, flash * 0.7f, flash * 0.4f, 0.0f);
}
