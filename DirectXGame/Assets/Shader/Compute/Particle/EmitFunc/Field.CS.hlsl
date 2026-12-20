// XZ 平面の長方形の範囲に、パーティクルを格子状に敷き詰める (Particle::FieldEmit::SetupFieldEmit から一度だけ実行される)
// index を (index % countX, index / countX) の格子に割り当て、placedCount 以降の粒は scale 0 で隠す

cbuffer ParticleCount : register(b0)
{
    uint particleCount;
};

cbuffer Config : register(b1)
{
    uint countX;
    uint countZ;
    uint placedCount;
    uint seed;

    float3 center;
    float spacing;

    float jitter;       // 間隔に対する割合
    float heightJitter; // [m]
    float emitScale;
    float padding;

    float4 emitColor;
};

StructuredBuffer<uint> indexList : register(t0);

RWStructuredBuffer<float3> positions : register(u0);
RWStructuredBuffer<float3> rotations : register(u1);
RWStructuredBuffer<float> scales : register(u2);
RWStructuredBuffer<float16_t4> color : register(u3);

uint Hash(inout uint x)
{
    x ^= x >> 16;
    x *= 0x7feb352d;
    x ^= x >> 15;
    x *= 0x846ca68b;
    x ^= x >> 16;
    return x;
}

// [-1, 1)
float RandSigned(inout uint state)
{
    return (Hash(state) >> 8) * (2.0f / 16777216.0f) - 1.0f;
}

[numthreads(128, 1, 1)]
void main(uint3 DTid : SV_DispatchThreadID)
{
    uint index = DTid.x;
    if (index >= particleCount)
    {
        return;
    }

    uint localIndex = indexList[index];
    rotations[localIndex] = float3(0.0f, 0.0f, 0.0f);
    color[localIndex] = float16_t4(emitColor.r, emitColor.g, emitColor.b, emitColor.a);

    if (index >= placedCount || countX == 0)
    {
        positions[localIndex] = center;
        scales[localIndex] = 0.0f;
        return;
    }

    uint ix = index % countX;
    uint iz = index / countX;

    // 範囲の中央に揃える
    float2 start = center.xz - float2(countX - 1, countZ - 1) * spacing * 0.5f;
    float2 xz = start + float2(ix, iz) * spacing;

    uint state = seed ^ (index * 0x9E3779B9u);
    Hash(state);
    xz += float2(RandSigned(state), RandSigned(state)) * jitter * spacing;
    float y = center.y + RandSigned(state) * heightJitter;

    positions[localIndex] = float3(xz.x, y, xz.y);
    scales[localIndex] = emitScale;
}
