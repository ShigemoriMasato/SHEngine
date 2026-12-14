// 霧 ② 移流: 風の模様を、風に乗せて流す
// 各マスが「1フレーム前、ここの空気はどこにいたか」を逆にたどり、そこの風をもらう
// (前向きに送ると、2つが同じマスに書いたり、誰も来ないマスができたりする)
#include "FogCommon.hlsli"

StructuredBuffer<float2> velocityIn : register(t0);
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

    // 1フレーム前にいた場所 (前フレームのグリッドでのマス単位)
    // グリッドがプレイヤーについて gridShift マスずれたので、前のグリッドでは cell + gridShift にあたる
    int2 previousCell = cell + gridShift;
    float2 velocity = ReadVelocity(velocityIn, previousCell);
    float2 previous = float2(previousCell) - velocity * deltaTime / cellSize;
    float2 advected = SampleVelocity(velocityIn, previous);

    // 前のグリッドの外 (新しく入ってきたマス) は、まだ何も起きていない静かな空気
    // 端の1マスぶんは端の風を延ばし(開いた境界)、それより外は0にしていく
    advected *= saturate(1.0f + DistanceFromGridEdge(previous));

    // 何もしなければ風は少しずつ弱まる
    velocityOut[index] = advected * exp(-velocityDissipation * deltaTime);
}
