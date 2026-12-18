// 霧 ③-1 発散: 「出ていく量 - 入ってくる量」
// マイナスなら空気が溜まっている、プラスなら薄くなっている
#include "FogCommon.hlsli"

StructuredBuffer<float2> velocity : register(t0);
RWStructuredBuffer<float> divergence : register(u0);

[numthreads(FOG_THREADS, 1, 1)]
void main(uint3 DTid : SV_DispatchThreadID)
{
    uint index = DTid.x;
    if (index >= CellCount())
    {
        return;
    }

    int2 cell = CellCoord(index);
    float2 vL = ReadVelocity(velocity, cell + int2(-1, 0));
    float2 vR = ReadVelocity(velocity, cell + int2(1, 0));
    float2 vD = ReadVelocity(velocity, cell + int2(0, -1));
    float2 vU = ReadVelocity(velocity, cell + int2(0, 1));

    divergence[index] = ((vR.x - vL.x) + (vU.y - vD.y)) * 0.5f / cellSize;
}
