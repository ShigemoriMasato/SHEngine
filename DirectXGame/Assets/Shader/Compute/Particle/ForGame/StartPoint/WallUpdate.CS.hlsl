cbuffer ParticleCount : register(b0)
{
    uint particleCount;
};

cbuffer DeltaTime : register(b1)
{
    uint deltaTime;
}

StructuredBuffer<uint> indexList : register(t0);
StructuredBuffer<float3> basePosition : register(t1);
StructuredBuffer<float3> stress : register(t2);
StructuredBuffer<float16_t4> baseColor : register(t3);
StructuredBuffer<float16_t4> addColor : register(t4);

Texture2D<float4> texture : register(t2);
SamplerState gSampler : register(s0);

RWStructuredBuffer<float3> positions : register(u0);
RWStructuredBuffer<float> scales : register(u2);
RWStructuredBuffer<float16_t4> color : register(u3);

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

    float3 targetPos = basePosition[index] + stress[index];
    positions[useIndex] = lerp(position[useIndex], targetPos, 1.0f - exp(-speed * deltaTime));
    color[useIndex] = baseColor[index] + addColor[index];
}
