// 海 初期化: 海面の粒を元の位置に戻し、飛沫を全て消す
#include "OceanCommon.hlsli"

RWStructuredBuffer<float4> surfaceMotion : register(u0);
RWStructuredBuffer<float4> sprayPositions : register(u1);
RWStructuredBuffer<float4> sprayVelocities : register(u2);
RWStructuredBuffer<float4> sprayColors : register(u3);

[numthreads(OCEAN_THREADS, 1, 1)]
void main(uint3 DTid : SV_DispatchThreadID)
{
    uint index = DTid.x;
    if (index < surfaceCount)
    {
        surfaceMotion[index] = float4(0.0f, 0.0f, 0.0f, 0.0f);
    }
    if (index < sprayCount)
    {
        sprayPositions[index] = float4(0.0f, 0.0f, 0.0f, 0.0f);
        sprayVelocities[index] = float4(0.0f, 0.0f, 0.0f, 0.0f);
        sprayColors[index] = float4(0.0f, 0.0f, 0.0f, 0.0f);
    }
}
