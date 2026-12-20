// 霧 ④-1 渦度: そのマスに風車を置いたら、どっち向きにどれくらい回るか
// 反時計回り(上から見て X→Z の向き)をプラスとする
#include "FogCommon.hlsli"

StructuredBuffer<float2> velocity : register(t0);
RWStructuredBuffer<float> curl : register(u0);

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

    curl[index] = ((vR.y - vL.y) - (vU.x - vD.x)) * 0.5f / cellSize;
}
