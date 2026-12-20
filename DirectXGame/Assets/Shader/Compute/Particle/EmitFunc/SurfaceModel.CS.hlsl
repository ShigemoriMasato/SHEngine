// モデルの表面に、テクスチャの色と密度でパーティクルを配置する (Particle::SurfaceModel::SetupSurfaceModel で設定する)
//
// 1. Alias テーブルで、面積に比例した確率で三角形を選ぶ
// 2. 三角形の中の一様な乱数位置の uv で、テクスチャを引く
// 3. A を密度とみなして抽選し、外れたら 1. からやり直す。A が高いところほど粒が集まる
// 4. 位置・法線 (rotations に入れる)・色を書き込む

cbuffer ParticleCount : register(b0)
{
    uint particleCount;
};

cbuffer Config : register(b1)
{
    uint triangleCount;
    uint seed;
    uint maxAttempts;
    uint overrideTexture; // kNoTexture ならマテリアルのテクスチャ

    float4 tintColor;

    float particleScale;
    float densityContrast;
};

static const uint kNoTexture = 0xffffffff;

// C++ の SurfaceTriangle と同じレイアウト (116byte)
struct Triangle
{
    float3 position[3];
    float3 normal[3];
    float2 uv[3];
    float4 color;
    uint textureIndex;
};

StructuredBuffer<uint> indexList : register(t0);
StructuredBuffer<Triangle> triangles : register(t1);
StructuredBuffer<float> aliasProbability : register(t2);
StructuredBuffer<uint> aliasIndex : register(t3);
// TextureData::GetHandle() の番号で引く
Texture2D<float4> textures[] : register(t8);

RWStructuredBuffer<float3> positions : register(u0);
RWStructuredBuffer<float3> rotations : register(u1); // 法線を入れる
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

// [0, 1)
float Rand01(inout uint state)
{
    // 0 は Hash の不動点なので、足してからかき混ぜる
    state += 0x9E3779B9u;
    uint x = state;
    return (Hash(x) >> 8) * (1.0f / 16777216.0f);
}

float4 LoadTexture(uint textureIndex, float2 uv)
{
    if (textureIndex == kNoTexture)
    {
        return float4(1.0f, 1.0f, 1.0f, 1.0f);
    }
    Texture2D<float4> tex = textures[NonUniformResourceIndex(textureIndex)];
    uint width, height;
    tex.GetDimensions(width, height);
    // 範囲の外は繰り返す (1 ちょうどは端の画素にする)
    float2 wrapped = uv - floor(uv);
    wrapped = select(uv == 1.0f, 1.0f, wrapped);
    uint2 texel = min(uint2(wrapped * float2(width, height)), uint2(width, height) - 1);
    return tex.Load(int3(texel, 0));
}

[numthreads(128, 1, 1)]
void main(uint3 DTid : SV_DispatchThreadID)
{
    uint index = DTid.x;
    if (index >= particleCount || triangleCount == 0)
    {
        return;
    }

    uint localIndex = indexList[index];
    uint state = seed ^ (index * 0x9E3779B9u);
    Hash(state);

    for (uint attempt = 0; attempt < maxAttempts; ++attempt)
    {
        // 1.
        uint triangleIndex = min(uint(Rand01(state) * triangleCount), triangleCount - 1);
        if (Rand01(state) >= aliasProbability[triangleIndex])
        {
            triangleIndex = aliasIndex[triangleIndex];
        }
        Triangle tri = triangles[triangleIndex];

        // 2. 平行四辺形で引いて、はみ出した半分を折り返す
        float r1 = Rand01(state);
        float r2 = Rand01(state);
        if (r1 + r2 > 1.0f)
        {
            r1 = 1.0f - r1;
            r2 = 1.0f - r2;
        }
        float3 w = float3(1.0f - r1 - r2, r1, r2);
        float2 uv = tri.uv[0] * w.x + tri.uv[1] * w.y + tri.uv[2] * w.z;
        float4 texel = LoadTexture(overrideTexture != kNoTexture ? overrideTexture : tri.textureIndex, uv);

        // 3.
        float density = texel.a > 0.0f ? pow(saturate(texel.a), densityContrast) : 0.0f;
        if (Rand01(state) >= density)
        {
            continue;
        }

        // 4.
        float3 normal = tri.normal[0] * w.x + tri.normal[1] * w.y + tri.normal[2] * w.z;
        float4 result = float4(texel.rgb * tri.color.rgb * tintColor.rgb, tintColor.a);

        positions[localIndex] = tri.position[0] * w.x + tri.position[1] * w.y + tri.position[2] * w.z;
        rotations[localIndex] = normal / max(length(normal), 1e-6f);
        scales[localIndex] = particleScale;
        color[localIndex] = float16_t4(result);
        return;
    }

    // 最後まで抽選に外れたものは隠す
    positions[localIndex] = float3(0.0f, 0.0f, 0.0f);
    rotations[localIndex] = float3(0.0f, 0.0f, 0.0f);
    scales[localIndex] = 0.0f;
    color[localIndex] = float16_t4(0.0f, 0.0f, 0.0f, 0.0f);
}
