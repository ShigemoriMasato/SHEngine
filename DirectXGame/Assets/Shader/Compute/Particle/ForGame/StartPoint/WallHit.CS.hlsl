cbuffer ParticleCount : register(b0)
{
    uint particleCount;
};

cbuffer HitConfig : register(b1)
{
    float3 hitPosition;
    float colorRadius;
    
    float stressRatio;      // stressを与えられる割合
    float stressRadius;     // stressを与えられる範囲
    float stressMax;        // stressの最大の強さ
}

StructuredBuffer<uint> indexList : register(t0);

RWStructuredBuffer<float3> positions : register(u0);
RWStructuredBuffer<float3> rotations : register(u1);
RWStructuredBuffer<float> scales : register(u2);
RWStructuredBuffer<float16_t4> color : register(u3);

RWStructuredBuffer<float16_t4> addColor : register(u4);
RWStructuredBuffer<float3> velocity : register(u5);

uint Hash(uint x)
{
    x ^= x >> 16;
    x *= 0x7feb352d;
    x ^= x >> 15;
    x *= 0x846ca68b;
    x ^= x >> 16;
    return x;
}

float randf(inout uint state)
{
    state = Hash(state);
    return state / 4294967296.0;
}

[numthreads(128, 1, 1)]
void main(uint3 DTid : SV_DispatchThreadID)
{
    int index = DTid.x;
    if (index >= particleCount)
    {
        return;
    }
    
    uint localIndex = indexList[index];
    
    float3 pos = positions[localIndex];
    float dist = length(pos - hitPosition);

    if (dist < colorRadius)
    {
        float ratio = 1.0f - dist / colorRadius;
        addColor[localIndex] += float16_t4(ratio, 0.0f, 0.0f, 1.0f);
        
        // stressを与える
        float3 dir = normalize(pos - hitPosition);
        float stress = min(stressMax, ratio * stressRatio);
        positions[localIndex] += dir * stress;
    }

    float localDist = length(pos);
    uint seed = index + asuint(dist);
    if(localDist >= stressRadius)
    {
        float fun = randf(seed);
        if(fun > stressRatio) {
            static const float randomStrength = 0.3f;
            float3 randomDir = normalize(float3(randf(seed) - 0.5f, randf(seed) - 0.5f, randf(seed) - 0.5f));
            float3 finalDir = normalize(randomDir * randomStrength + randomStrength * (1.0f - randomStrength));
            velocity[localIndex] = finalDir * randf(seed) * stressMax;
        }
    }
}
