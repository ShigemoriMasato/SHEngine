// 霧 ① 外力: プレイヤーの周りの風を、プレイヤーの速度に近づける
// 近いマスほど強く、平面(planeY)から離れた高さにいるときは弱くする
#include "FogCommon.hlsli"

RWStructuredBuffer<float2> velocity : register(u0);

[numthreads(FOG_THREADS, 1, 1)]
void main(uint3 DTid : SV_DispatchThreadID)
{
    uint index = DTid.x;
    if (index >= CellCount())
    {
        return;
    }

    int2 cell = CellCoord(index);
    float2 toCell = CellCenterWorld(cell) - playerPosition.xz;
    float weight = exp(-dot(toCell, toCell) / (forceRadius * forceRadius));

    float dy = playerPosition.y - planeY;
    weight *= exp(-dy * dy / (thickness * thickness));

    // 止まっているときに周りの風まで止めないよう、動いている分だけ効かせる
    float2 target = playerVelocity.xz;
    weight *= saturate(length(target) * 2.0f);

    float t = 1.0f - exp(-weight * forceStrength * deltaTime);
    velocity[index] = lerp(velocity[index], target, t);
}
