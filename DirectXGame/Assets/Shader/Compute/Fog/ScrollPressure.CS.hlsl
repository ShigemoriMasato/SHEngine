// 霧 ③-1.5 圧力をずらす: 前フレームの圧力(ヤコビ法の初期値)を、グリッドがずれたマス数だけ移す
// 前のグリッドの外から入ってきたマスは0から始める
#include "FogCommon.hlsli"

StructuredBuffer<float> pressureIn : register(t0);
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
    pressureOut[index] = ReadPressure(pressureIn, cell + gridShift);
}
