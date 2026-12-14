// 霧 ④-2 渦度強調: 移流の補間でぼやけていく渦を、回っている向きに押し足す
// |渦度| の坂で渦の中心の方向 N を求め、それを90度回した向き(渦を回す向き)に力を足す
#include "FogCommon.hlsli"

StructuredBuffer<float> curl : register(t0);
RWStructuredBuffer<float2> velocity : register(u0);

float ReadCurl(int2 cell)
{
    return InGrid(cell) ? abs(curl[CellIndex(cell)]) : 0.0f;
}

[numthreads(FOG_THREADS, 1, 1)]
void main(uint3 DTid : SV_DispatchThreadID)
{
    uint index = DTid.x;
    if (index >= CellCount())
    {
        return;
    }

    int2 cell = CellCoord(index);
    float2 gradient = float2(
        ReadCurl(cell + int2(1, 0)) - ReadCurl(cell + int2(-1, 0)),
        ReadCurl(cell + int2(0, 1)) - ReadCurl(cell + int2(0, -1))) * 0.5f / cellSize;

    float len = length(gradient);
    if (len < 1e-5f)
    {
        return;
    }
    float2 N = gradient / len;
    float omega = curl[index];

    float2 force = vorticity * cellSize * float2(N.y * omega, -N.x * omega);
    velocity[index] += force * deltaTime;
}
