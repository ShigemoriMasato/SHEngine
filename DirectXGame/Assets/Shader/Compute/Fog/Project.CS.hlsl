// 霧 ③-3 圧力の坂を引く: 圧力の高い方から低い方へ空気を逃がし、詰まりをなくす
// 結果は VelocityA に書き、次のフレームの移流と粒の更新で使う
// 範囲の外の圧力は0 (開いている) なので、端で溜まった空気は外へ抜ける
#include "FogCommon.hlsli"

StructuredBuffer<float2> velocityIn : register(t0);
StructuredBuffer<float> pressure : register(t1);
RWStructuredBuffer<float2> velocityOut : register(u0);

[numthreads(FOG_THREADS, 1, 1)]
void main(uint3 DTid : SV_DispatchThreadID)
{
    uint index = DTid.x;
    if (index >= CellCount())
    {
        return;
    }

    int2 cell = CellCoord(index);
    float pL = ReadPressure(pressure, cell + int2(-1, 0));
    float pR = ReadPressure(pressure, cell + int2(1, 0));
    float pD = ReadPressure(pressure, cell + int2(0, -1));
    float pU = ReadPressure(pressure, cell + int2(0, 1));

    // 外周も開いているので、外へ向かう風はそのまま残す
    velocityOut[index] = velocityIn[index] - float2(pR - pL, pU - pD) * 0.5f / cellSize;
}
