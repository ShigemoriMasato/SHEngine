// 壁を壊す演出の状態を初期化する (Initialize の後 / やり直し時)
#include "BreakCommon.hlsli"

[numthreads(128, 1, 1)]
void main(uint3 DTid : SV_DispatchThreadID)
{
    uint index = DTid.x;
    if (index >= particleCount)
    {
        return;
    }

    velocity[index] = float3(0.0f, 0.0f, 0.0f);
    addColor[index] = float16_t4(0.0f, 0.0f, 0.0f, 0.0f);
    loose[index] = 0.0f;

    uint localIndex = indexList[index];
    rotations[localIndex] = float3(0.0f, 0.0f, 0.0f);
}
