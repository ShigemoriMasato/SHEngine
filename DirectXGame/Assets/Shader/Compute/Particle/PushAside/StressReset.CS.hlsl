cbuffer ParticleCount : register(b0)
{
    uint particleCount;
}

StructuredBuffer<uint> indexList : register(t0);

RWStructuredBuffer<float3> stresses : register(u4);

[numthreads(128, 1, 1)]
void main(uint3 DTid : SV_DispatchThreadID)
{
    int index = DTid.x;
    if (index >= particleCount)
    {
        return;
    }

    stresses[index] = float3(0.0f, 0.0f, 0.0f);
}
