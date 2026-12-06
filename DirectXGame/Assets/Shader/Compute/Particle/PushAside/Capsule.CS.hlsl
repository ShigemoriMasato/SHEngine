cbuffer ParticleCount : register(b0)
{
    uint particleCount;
}

cbuffer Config : register(b1)
{
    int capsuleCount;
}

cbuffer DeltaTime : register(b2)
{
    float deltaTime;
}

struct Capsule
{
    float3 centerA;
    float radiusA;
    float3 centerB;
    float radiusB;
};

StructuredBuffer<uint> indexList : register(t0);
StructuredBuffer<Capsule> capsules : register(t1);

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

    for(int i = 0; i < capsuleCount; i++)
    {
        Capsule c = capsules[i];

        // 線分AB上で最も近い点を求める(A==Bなら球として扱う)
        float3 ab = c.centerB - c.centerA;
        float abLenSq = dot(ab, ab);
        float t = abLenSq > 1e-8f ? saturate(dot(pos - c.centerA, ab) / abLenSq) : 0.0f;
        float3 closest = c.centerA + ab * t;
        // 両端で半径が違う場合は線形に補間する
        float radius = lerp(c.radiusA, c.radiusB, t);

        float3 dir = pos - closest;
        float dist = length(dir);

        // 近ければ近いほど強く押し出される(軸上ちょうどの点は方向が決まらないので除外)
        if (dist < radius && dist > 1e-6f)
        {
            float3 n = dir / dist;
            stress += n * (radius - dist);
        }
    }

    if (length(stress) > 0.0f)
    {
        colors[useIndex] = float16_t4(1.0f, 0.0f, 0.0f, 1.0f);
    }
    else
    {
        colors[useIndex] = float16_t4(1.0f, 1.0f, 1.0f, 1.0f);
    }

    stresses[index] = stress;
}
