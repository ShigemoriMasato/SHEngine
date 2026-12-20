// 海 ① 海面に力を加える
//   - 物体が近くを動くと、水面が押し上げられたり引き下げられたりする
//   - 落ちてきた飛沫が水面を叩く
#include "OceanCommon.hlsli"

RWStructuredBuffer<float3> state : register(u0);
RWStructuredBuffer<int> impulses : register(u1);

[numthreads(OCEAN_THREADS, 1, 1)]
void main(uint3 DTid : SV_DispatchThreadID)
{
    uint index = DTid.x;
    if (index >= gridSize * gridSize)
    {
        return;
    }

    float3 s = state[index];
    float2 xz = CellCenter(index);

    // ---- 前のフレームに落ちた飛沫 ----
    float impact = clamp(float(impulses[index]) / IMPULSE_SCALE * impactStrength, -3.0f, 3.0f);
    impulses[index] = 0;
    s.y += impact;
    s.z += abs(impact) * foamGain;

    // ---- 物体 ----
    float3 surface = float3(xz.x, waterLevel + Swell(xz) + s.x, xz.y);
    // 高く持ち上がった水はちぎれる (これがないと、水面が物体に貼り付いてどこまでもついていく)
    float hold = saturate(1.0f - abs(s.x) / max(maxWaveHeight, 0.01f));
    for (uint i = 0; i < bodyCount; ++i)
    {
        BodyContact contact = ContactBody(bodies[i], surface);
        float weight = saturate(1.0f - contact.gap / max(bodyPushRange, 0.01f));
        weight *= weight;
        if (weight <= 0.0f)
        {
            continue;
        }
        // 物体が水を押す速さ。水面が真横にあるときも、進む側は盛り上がり、後ろは下がる
        float push = dot(contact.velocity, contact.normal);
        float target = push * (contact.normal.y + 0.5f * (1.0f - abs(contact.normal.y)));
        s.y = lerp(s.y, target, (1.0f - exp(-bodyPush * weight * deltaTime)) * hold);
        s.z += weight * length(contact.velocity) * foamGain * deltaTime;
    }

    s.z = min(s.z, 1.5f);
    state[index] = s;
}
