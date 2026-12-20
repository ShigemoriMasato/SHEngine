// StartPoint の壁を壊す演出 (WallReset / WallInteract / WallExplode / BreakUpdate) の共通部分
// (StartPoint::BreakGPUState と同じ並び。StartPoint.cpp で各グラフを組み立てる)
//
// バッファの添字:
//   パーティクル共通 (positions/rotations/scales/colors) : indexList[index] (= localIndex)
//   StartPoint のバッファ (velocity/addColor/loose/Road*) : index

cbuffer ParticleCount : register(b0)
{
    uint particleCount;
};

static const uint kPhaseWall = 0;      // 壁 (インタラクトで少しずつほぐれる)
static const uint kPhaseBroken = 1;    // 完全に壊れて吹き飛んでいる
static const uint kPhaseRoad = 2;      // 道の座標へ補完中

cbuffer BreakState : register(b1)
{
    float3 hitPosition;     // インタラクトした位置 (エミッターのローカル)
    float deltaTime;

    uint phase;
    uint hitCount;          // インタラクトした回数
    float phaseTime;        // 今のフェーズに入ってからの秒数
    float particleScale;

    uint2 wallSize;
    float time;
    float shockRadius;      // 衝撃が届く半径

    float shockStrength;    // 衝撃で押し出す強さ
    float loosenDepth;      // 1回のインタラクトでほぐれる深さ (壁の縁からの割合)
    float loosenSpeed;      // ほぐれた粒の初速
    float explodeStrength;  // 完全に壊れたときの初速

    float springSharpness;  // 壁に残っている粒が元の位置へ戻る速さ
    float looseDrag;        // ほぐれた粒の減速
    float brokenDrag;       // 吹き飛んだ粒の減速
    float roadSharpness;    // 道へ補完する速さ

    float roadStagger;      // 粒ごとの補完開始のばらつき[秒]
    float roadBlendTime;    // 補完の強さが最大になるまで[秒]
    float rippleTime;       // 最後に叩いて大きな波が立ってからの秒数
    float statePadding;
};

StructuredBuffer<uint> indexList : register(t0);

RWStructuredBuffer<float3> positions : register(u0);
RWStructuredBuffer<float3> rotations : register(u1);
RWStructuredBuffer<float> scales : register(u2);
RWStructuredBuffer<float16_t4> color : register(u3);

RWStructuredBuffer<float3> velocity : register(u4);
RWStructuredBuffer<float16_t4> addColor : register(u5);
RWStructuredBuffer<float> loose : register(u6);    // 0: 壁に固定 / 1: ほぐれた (自由に動く)

uint Hash(uint x)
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
    state = Hash(state);
    return (state >> 8) * (1.0f / 16777216.0f);
}

float3 RandDir(inout uint state)
{
    float z = Rand01(state) * 2.0f - 1.0f;
    float a = Rand01(state) * 6.28318530718f;
    float r = sqrt(saturate(1.0f - z * z));
    return float3(r * cos(a), r * sin(a), z);
}

uint WallParticleCount()
{
    return wallSize.x * wallSize.y;
}

float WallScale()
{
    // WallInitialize と同じ (scale + 0.01)
    return particleScale + 0.01f;
}

// WallInitialize で置いた元の位置 (index から求める)
float3 WallOrigin(uint index)
{
    float2 uv = float2(
        (index % wallSize.x) / (float) wallSize.x,
        (index / wallSize.x) / (float) wallSize.y);
    return (float3(uv.x, 1.0f - uv.y, 0.0f) + float3(-0.5f, -0.5f, 0.0f)) * float3(wallSize.x, wallSize.y, 1.0f) * particleScale;
}

float2 WallHalfSize()
{
    return float2(wallSize) * particleScale * 0.5f;
}

// 縁からの距離を 0(縁) ~ 1(中心) にしたもの
float EdgeDepth(float3 origin)
{
    float2 halfSize = max(WallHalfSize(), 1e-4f);
    float2 d = (halfSize - abs(origin.xy)) / min(halfSize.x, halfSize.y);
    return saturate(min(d.x, d.y));
}

// 縁をギザギザにするためのノイズ (-1 ~ 1)。粒ごとではなく塊ごとに揃える
float EdgeNoise(float3 origin)
{
    float cell = max(particleScale * 6.0f, 1e-4f);
    int2 c = int2(floor(origin.xy / cell));
    uint state = Hash(uint(c.x) * 73856093u ^ uint(c.y) * 19349663u);
    return Rand01(state) * 2.0f - 1.0f;
}
