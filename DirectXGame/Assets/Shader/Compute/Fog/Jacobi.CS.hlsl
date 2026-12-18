// 霧 ③-2 圧力 (ヤコビ法の1回分): 周りの圧力の平均 + 自分の溜まり具合
// 読む側と書く側を分けて(ピンポン)、ループで何回もくり返す。1回で影響が1マス広がる
#include "FogCommon.hlsli"

StructuredBuffer<float> pressureIn : register(t0);
StructuredBuffer<float> divergence : register(t1);
RWStructuredBuffer<float> pressureOut : register(u0);

[numthreads(FOG_THREADS, 1, 1)]
void main(uint3 DTid : SV_DispatchThreadID)
{
    uint index = DTid.x;
    if (index >= CellCount())
    {
        return;
    }

    int2 cell = CellCoord(index);
    float pL = ReadPressure(pressureIn, cell + int2(-1, 0));
    float pR = ReadPressure(pressureIn, cell + int2(1, 0));
    float pD = ReadPressure(pressureIn, cell + int2(0, -1));
    float pU = ReadPressure(pressureIn, cell + int2(0, 1));

    pressureOut[index] = (pL + pR + pD + pU - divergence[index] * cellSize * cellSize) * 0.25f;
}
