// 霧: 粒を霧の範囲・高さの範囲に散らし、その位置を戻る位置にする
#include "FogCommon.hlsli"

RWStructuredBuffer<float3> positions : register(u0);
RWStructuredBuffer<float3> basePositions : register(u1);
RWStructuredBuffer<float3> velocities : register(u2);
RWStructuredBuffer<float4> colors : register(u3);

[numthreads(FOG_THREADS, 1, 1)]
void main(uint3 DTid : SV_DispatchThreadID)
{
    uint index = DTid.x;
    if (index >= particleCount)
    {
        return;
    }

    uint state = Pcg(index ^ Pcg(seed));
    // 霧の範囲はワールドに固定 (流体のグリッドとは別)
    float2 xz = fogAreaOrigin + float2(Random01(state), Random01(state)) * fogAreaSize;
    float y = lerp(fogBottomY, fogTopY, Random01(state));
    float3 position = float3(xz.x, y, xz.y);

    positions[index] = position;
    basePositions[index] = position;
    velocities[index] = float3(0.0f, 0.0f, 0.0f);
    colors[index] = fogColor;
}
