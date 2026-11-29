cbuffer ParticleCount : register(b0)
{
    uint particleCount;
}

cbuffer Config : register(b1)
{
    int sphereCount;
}

cbuffer DeltaTime : register(b2)
{
    float deltaTime;
}

struct Sphere
{
    float3 center;
    float radius;
};

StructuredBuffer<uint> indexList : register(t0);
StructuredBuffer<Sphere> spheres : register(t1);

RWStructuredBuffer<float3> basePositions : register(u0);
RWStructuredBuffer<float3> positions : register(u1);
RWStructuredBuffer<float16_t4> colors : register(u3);

RWStructuredBuffer<float3> stresses : register(u4);

[numthreads(128, 1, 1)]
void main(uint3 DTid : SV_DispatchThreadID)
{
    int index = DTid.x;
    if (index >= particleCount)
    {
        return;
    }

    uint useIndex = indexList[index];
    float3 stress = float3(0.0f, 0.0f, 0.0f);
    float3 pos = basePositions[index];

    for(int i = 0; i < sphereCount; i++)
    {
        Sphere s = spheres[i];
        float3 dir = pos - s.center;
        float dist = length(dir);

        // 近ければ近いほど強く押し出される
        if (dist < s.radius)
        {
            float3 n = normalize(dir);
            stress += n * (s.radius - dist);
        }
    }

    if(length(stress) > 0.0f){
        colors[useIndex] = float16_t4(1.0f, 0.0f, 0.0f, 1.0f);
    }else{
        colors[useIndex] = float16_t4(1.0f, 1.0f, 1.0f, 1.0f);
    }

    stresses[index] += stress;
}
