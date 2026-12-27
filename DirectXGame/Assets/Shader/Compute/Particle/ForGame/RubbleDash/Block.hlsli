// ブロックの粒 (Block.MS.hlsl で描く小さな立方体) に共通する部分
// 壁の1マスを小さな立方体で組み、壊れると 1マス → 8つの塊 → 1粒 の順に割れながら崩れる
//
// 同じ塊の粒は、同じ種・同じ計算で動かす。1粒ずつ別に計算しても、塊の形が保たれる
//
// stretches は回転 (回転軸 x 角度) として使う
// states: x=状態 y=壊れてからの秒数 z=壁の番号 w=ひびの深さ(壁) / 1なら吸い込まれる(破片)
#ifndef RUBBLE_DASH_BLOCK_HLSLI
#define RUBBLE_DASH_BLOCK_HLSLI
#include "Common.hlsli"

RWStructuredBuffer<float3> centers : register(u6);  // 塊の中心

static const float kModeWall = 0.0f;
static const float kModeWhole = 1.0f;   // 1マスのまま崩れている
static const float kModeChunk = 2.0f;   // 8つに割れた
static const float kModeGrain = 3.0f;   // 1粒になった
static const float kModeGone = 4.0f;
static const float kModeGalaxy = 5.0f;  // 赤い壁だけが使う

float4 QuatMul(float4 a, float4 b)
{
    return float4(a.w * b.xyz + b.w * a.xyz + cross(a.xyz, b.xyz), a.w * b.w - dot(a.xyz, b.xyz));
}

float3 Rotate(float4 q, float3 v)
{
    const float3 t = 2.0f * cross(q.xyz, v);
    return v + q.w * t + cross(q.xyz, t);
}

float4 QuatFromVector(float3 v)
{
    const float angle = length(v);
    if (angle < 1e-5f)
    {
        return float4(0.0f, 0.0f, 0.0f, 1.0f);
    }
    return float4(v / angle * sin(angle * 0.5f), cos(angle * 0.5f));
}

float3 VectorFromQuat(float4 q)
{
    q = normalize(q);
    q = q.w < 0.0f ? -q : q;
    const float len = length(q.xyz);
    return len < 1e-5f ? float3(0.0f, 0.0f, 0.0f) : q.xyz / len * 2.0f * atan2(len, q.w);
}

void WriteBlock(uint id, float3 position, float scale, float3 color, float glow, float3 rotation)
{
    Write(id, position, scale, color, glow, rotation);
}

// 1マスの中での、粒の並び方
struct Lattice
{
    uint3 grain;    // マスの中の何番目か
    uint3 count;    // マスを何個で組むか
    float spacing;

    // マスの中心からの位置
    float3 GetOffset()
    {
        return (float3(grain) + 0.5f - float3(count) * 0.5f) * spacing;
    }
    // 8つに割れたときに、どちら側か (0 or 1)
    uint3 GetSide()
    {
        return uint3(grain.x * 2 >= count.x, grain.y * 2 >= count.y, grain.z * 2 >= count.z);
    }
    // 割れた塊の中心の、マスの中心からの位置
    float3 GetChunkOffset()
    {
        return (float3(GetSide()) - 0.5f) * float3(count) * 0.5f * spacing;
    }
};

// ブロックらしく、上の縁を明るく、下と横の縁を暗くする
float GetBevel(Lattice lattice)
{
    float bevel = 1.0f;
    if (lattice.grain.x == 0 || lattice.grain.x == lattice.count.x - 1)
    {
        bevel = 0.86f;
    }
    if (lattice.grain.y == 0)
    {
        bevel = 0.7f;
    }
    else if (lattice.grain.y == lattice.count.y - 1)
    {
        bevel = 1.2f;
    }
    return bevel;
}

// ひび: ブロックを、マスごとに違う位置で縦横に割ってずらす
// 戻り値: 粒をずらす量
float3 GetCrackOffset(Lattice lattice, uint cellSeed, float crack)
{
    const float splitX = 1.0f + floor(Rand01(cellSeed) * (lattice.count.x - 1));
    const float splitY = 1.0f + floor(Rand01(cellSeed) * (lattice.count.y - 1));
    // 割れ目を少し斜めにして、一直線に見えないようにする
    const float slant = Rand01(cellSeed) < 0.5f ? 0.0f : 1.0f;
    const float sideX = lattice.grain.x + (lattice.grain.y * 2 >= lattice.count.y ? slant : 0.0f) >= splitX ? 1.0f : -1.0f;
    const float sideY = lattice.grain.y >= splitY ? 1.0f : -1.0f;
    const float open = lattice.spacing * 0.3f * saturate(crack * 1.4f - 0.2f);
    return float3(sideX * open, sideY * open, sideX * sideY * open * 0.8f);
}

struct Crumble
{
    float gravity;
    float push;             // 飛び出す勢い
    float chunkSeconds;     // 8つに割れるまで
    float grainSeconds;     // 1粒になるまで
    float life;             // 飛び散った破片が消えるまで
};

// 崩れ始める。粒の向きは、壁だったときのまま引き継ぐ
void StartCrumble(uint index, inout float4 state, float3 center, float2 breakCenter, bool isAbsorbed, uint cellSeed, Crumble config)
{
    const float2 away = center.xy - breakCenter;
    const float len = length(away);
    uint seed = Hash(cellSeed + 11u);
    velocities[index] = float3(away / max(len, 0.7f) * RandRange(seed, 1.5f, 8.0f), RandRange(seed, 2.0f, 15.0f)) * config.push;
    centers[index] = center;
    // 当たった所から外へ、順に外れていく
    state = float4(kModeWhole, -(len * 0.012f + 0.07f * Rand01(seed)), state.z, isAbsorbed ? 1.0f : 0.0f);
}

// 崩れている粒を1フレーム進める
void UpdateCrumble(uint index, uint id, inout float4 state, Lattice lattice, uint cellSeed, Crumble config, float3 wallColor)
{
    const bool isAbsorbed = state.w > 0.5f;
    float3 center = centers[index];
    float3 velocity = velocities[index];
    float4 rotation = QuatFromVector(stretches[id]);
    const float3 offset = lattice.GetOffset();
    const float3 chunkOffset = lattice.GetChunkOffset();
    const uint3 side = lattice.GetSide();
    const uint chunkSeed = Hash(cellSeed + 101u + side.x + side.y * 2 + side.z * 4);

    state.y += deltaTime;
    center.z -= flow;
    if (state.y >= 0.0f)
    {
        // ---- 割れる ----
        uint timing = Hash(cellSeed + 23u);
        const float late = Rand01(timing) * 0.35f + 0.85f;
        if (state.x == kModeWhole && state.y > config.chunkSeconds * late)
        {
            uint seed = chunkSeed;
            const float3 outward = Rotate(rotation, chunkOffset);
            center += outward;
            velocity += normalize(outward) * RandRange(seed, 1.5f, 5.0f) * config.push;
            state.x = kModeChunk;
        }
        else if (state.x == kModeChunk && state.y > config.grainSeconds * late)
        {
            uint seed = Hash(index + 31u);
            center += Rotate(rotation, offset - chunkOffset);
            velocity += RandDir(seed) * RandRange(seed, 0.5f, 3.0f) * config.push;
            state.x = kModeGrain;
        }

        // ---- 落ちる ----
        uint spinSeed = state.x == kModeWhole ? Hash(cellSeed + 47u) : (state.x == kModeChunk ? Hash(chunkSeed + 1u) : Hash(index + 53u));
        const float3 axis = RandDir(spinSeed);
        const float spin = RandRange(spinSeed, 1.5f, 4.0f) * (state.x == kModeWhole ? 1.0f : 2.2f);
        velocity.y -= config.gravity * deltaTime;
        center += velocity * deltaTime;
        rotation = QuatMul(QuatFromVector(axis * spin * deltaTime), rotation);

        // 地面で跳ねる
        const float radius = lattice.spacing * lattice.count.x * (state.x == kModeWhole ? 0.5f : (state.x == kModeChunk ? 0.25f : 0.125f));
        if (center.y < radius && velocity.y < 0.0f)
        {
            center.y = radius;
            velocity = float3(velocity.x * 0.7f, velocity.y * -0.35f, velocity.z * 0.7f);
        }
    }

    float3 position = center;
    if (state.x == kModeWhole)
    {
        position += Rotate(rotation, offset);
    }
    else if (state.x == kModeChunk)
    {
        position += Rotate(rotation, offset - chunkOffset);
    }

    // 撃って壊したブロックは、取れる物の色(金)に変わる
    const float gold = isAbsorbed ? saturate(state.y / 0.25f) : 0.0f;
    float3 color = lerp(wallColor, kGold * GetBevel(lattice), gold);
    float glow = 0.1f + 0.3f * gold;
    float scale = lattice.spacing;

    if (isAbsorbed && state.x == kModeGrain)
    {
        // 粒になった順に、渦を巻いて吸い込まれる
        uint seed = Hash(index + 5u);
        const float rushTime = state.y - config.grainSeconds * 1.2f - 0.2f * Rand01(seed);
        if (rushTime > 0.0f)
        {
            float3 unused;
            if (RushToPlayer(position, rushTime * 2.0f, 0.5f + 0.7f * Rand01(seed), unused) || rushTime > 4.0f)
            {
                state.x = kModeGone;
            }
            center = position;
            const float white = saturate(rushTime / 0.35f);
            color = lerp(color, kWhite, white * 0.6f);
            glow += 0.35f * white;
            scale *= 1.0f - 0.5f * white;
        }
    }
    else if (!isAbsorbed)
    {
        uint seed = Hash(index + 5u);
        const float life = config.life * (0.75f + 0.25f * Rand01(seed));
        scale *= 1.0f - smoothstep(life * 0.7f, life, state.y);
        if (state.y > life)
        {
            state.x = kModeGone;
        }
    }

    centers[index] = center;
    velocities[index] = velocity;
    WriteBlock(id, position, scale * NearFade(position, 2.0f, 4.0f), color, glow, VectorFromQuat(rotation));
    if (state.x == kModeGone)
    {
        Hide(id);
    }
}

#endif
