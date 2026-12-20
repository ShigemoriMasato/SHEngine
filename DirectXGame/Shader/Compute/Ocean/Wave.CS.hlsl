// 海 ② 波を広げる (半フレーム分。1フレームに A→B, B→A の2回実行する)
// 隣より低ければ上へ、高ければ下へ引かれる。これだけで波紋が周りへ伝わっていく
#include "OceanCommon.hlsli"

StructuredBuffer<float3> source : register(t0);
RWStructuredBuffer<float3> destination : register(u0);

[numthreads(OCEAN_THREADS, 1, 1)]
void main(uint3 DTid : SV_DispatchThreadID)
{
    uint index = DTid.x;
    if (index >= gridSize * gridSize)
    {
        return;
    }

    float3 s = source[index];
    float dt = deltaTime * 0.5f;
    if (dt > 1e-6f)
    {
        int2 cell = int2(index % gridSize, index / gridSize);
        float3 average = (source[CellIndex(cell + int2(1, 0))] + source[CellIndex(cell + int2(-1, 0))]
            + source[CellIndex(cell + int2(0, 1))] + source[CellIndex(cell + int2(0, -1))]) * 0.25f;

        // 1回に進める距離が1マスに近づくと発散するので、上限を付ける
        float courant = min(waveSpeed * dt / cellSize, 0.6f);
        s.y += courant * courant * 4.0f * (average.x - s.x) / dt;
        s.y -= waveRestore * s.x * dt;
        // マスごとにギザギザになる波だけをならす
        s.y = lerp(s.y, average.y, 0.02f);
        s.y *= exp(-waveDamping * dt);
        s.x += s.y * dt;

        // 泡は少しずつにじんで消える。激しく動く水面では増える
        s.z = lerp(s.z, average.z, 0.05f);
        s.z += max(abs(s.y) - 1.5f, 0.0f) * foamGain * dt * 0.3f;
        s.z = min(s.z * exp(-foamDecay * dt), 1.5f);

        // 格子の端で波が跳ね返らないように、近づくほど消す
        float2 fromEdge = min(float2(cell), float(gridSize) - 1.0f - float2(cell));
        s.xy *= lerp(0.9f, 1.0f, saturate(min(fromEdge.x, fromEdge.y) / 16.0f));
    }
    destination[index] = s;
}
