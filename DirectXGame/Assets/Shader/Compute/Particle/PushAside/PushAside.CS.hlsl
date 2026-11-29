cbuffer ParticleCount : register(b0)
{
    uint particleCount;
}

cbuffer DeltaTime : register(b1)
{
    float deltaTime;
}

StructuredBuffer<uint> indexList : register(t0);
StructuredBuffer<float3> basePositions : register(t1);
StructuredBuffer<float3> stresses : register(t2);

RWStructuredBuffer<float3> positions : register(u0);

[numthreads(128, 1, 1)]
void main(uint3 DTid : SV_DISPATCHTHREADID)
{
    uint index = DTid.x;

    if(index >= particleCount)
    {
        return;
    }

    int useIndex = indexList[index];
    float3 currentPos = positions[useIndex];
    float3 pos = basePositions[index];
    float3 stress = stresses[index];
    float3 targetPos = pos + stress;

    const float speed = 10.0f;
    
    positions[useIndex] = lerp(currentPos, targetPos, 1.0f - exp(-speed * deltaTime));
}