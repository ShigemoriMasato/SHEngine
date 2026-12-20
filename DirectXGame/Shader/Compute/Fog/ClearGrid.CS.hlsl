// 霧: 初期化時に風と圧力を0にする
#include "FogCommon.hlsli"

RWStructuredBuffer<float2> velocityA : register(u0);
RWStructuredBuffer<float2> velocityB : register(u1);
RWStructuredBuffer<float> pressureA : register(u2);
RWStructuredBuffer<float> pressureB : register(u3);

[numthreads(FOG_THREADS, 1, 1)]
void main(uint3 DTid : SV_DispatchThreadID)
{
    uint index = DTid.x;
    if (index >= CellCount())
    {
        return;
    }
    velocityA[index] = float2(0.0f, 0.0f);
    velocityB[index] = float2(0.0f, 0.0f);
    pressureA[index] = 0.0f;
    pressureB[index] = 0.0f;
}
