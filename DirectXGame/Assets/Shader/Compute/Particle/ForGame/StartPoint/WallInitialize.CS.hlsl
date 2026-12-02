cbuffer ParticleCount : register(b0)
{
    uint particleCount;
};

cbuffer WallSize : register(b1)
{
    uint2 wallSize;
};

cbuffer Scale : register(b2)
{
    // 敷き詰める場合は0.11f
    float scale;
}

StructuredBuffer<uint> indexList : register(t0);

RWStructuredBuffer<float3> positions : register(u0);
RWStructuredBuffer<float> scales : register(u2);
RWStructuredBuffer<float3> basePosition : register(u4);

[numthreads(128, 1, 1)]
void main(uint3 DTid : SV_DispatchThreadID)
{
    int index = DTid.x;
    uint useParticleNum = wallSize.x * wallSize.y;
    if (index >= particleCount || index >= useParticleNum)
    {
        return;
    }

    // uvを求める
    float2 uv = float2(
    (index % wallSize.x) / (float) wallSize.x,
    (index / wallSize.x) / (float) wallSize.y);
    
    uint localIndex = indexList[index];
    basePosition[index] = (float3(uv.x, 1 - uv.y, 0.0f) + float3(-0.5f, -0.5f, 0.0f)) * float3(wallSize.x * 0.1, wallSize.y * 0.1, 1.0f);
    scales[localIndex] = scale;

    positions[localIndex] = basePosition[index];
}
