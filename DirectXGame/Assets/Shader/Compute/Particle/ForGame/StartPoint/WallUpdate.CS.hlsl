cbuffer ParticleCount : register(b0)
{
    uint particleCount;
};

cbuffer DeltaTime : register(b1)
{
    uint deltaTime;
}

cbuffer Color : register(b2)
{
    float4 baseColor;
}

StructuredBuffer<uint> indexList : register(t0);
StructuredBuffer<float16_t4> addColor : register(t1);

RWStructuredBuffer<float3> positions : register(u0);
RWStructuredBuffer<float> scales : register(u2);
RWStructuredBuffer<float16_t4> color : register(u3);
RWStructuredBuffer<float3> velocity : register(u4);

[numthreads(128, 1, 1)]
void main(uint3 DTid : SV_DispatchThreadID)
{
    int index = DTid.x;
    if (index >= particleCount)
    {
        return;
    }
    
    uint localIndex = indexList[index];
    
    if (scales[localIndex] < 1e-6f)
    {
        return;
    }
    
    uint useIndex = indexList[index];
    const float speed = 1.0f;

    velocity[index] *= exp(-speed * deltaTime);

    float3 targetPos = positions[useIndex] + velocity[index];
    positions[useIndex] = lerp(positions[useIndex], targetPos, 1.0f - exp(-speed * deltaTime));
    color[useIndex] = float16_t4(baseColor) + addColor[index];
}
