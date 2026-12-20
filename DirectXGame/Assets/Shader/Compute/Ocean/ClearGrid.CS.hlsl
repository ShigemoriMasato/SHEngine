// 海 初期化: 海面を静かな状態にする
#include "OceanCommon.hlsli"

RWStructuredBuffer<float3> stateA : register(u0);
RWStructuredBuffer<float3> stateB : register(u1);
RWStructuredBuffer<int> impulses : register(u2);

[numthreads(OCEAN_THREADS, 1, 1)]
void main(uint3 DTid : SV_DispatchThreadID)
{
    uint index = DTid.x;
    if (index >= gridSize * gridSize)
    {
        return;
    }
    stateA[index] = float3(0.0f, 0.0f, 0.0f);
    stateB[index] = float3(0.0f, 0.0f, 0.0f);
    impulses[index] = 0;
}
