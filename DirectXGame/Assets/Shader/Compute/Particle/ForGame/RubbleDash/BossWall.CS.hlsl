// 赤い壁。1マスの1層を 4x4x8 の小さな立方体で組み、12層重ねる
//   壁 : 層ごとに明るさを変え、横やトンネルの中から何層あるか分かるようにする。弾かれると波打つ
//   穴の周り : 残ったブロックにひびが入る
//   破片 : 掘った層のブロックが外れ、割れながら崩れ落ちる
//   銀河 : 貫いた後、残った壁が空で大きな渦巻きになる
// states: 銀河のときだけ w=集まり始めるまでの秒数
#include "Block.hlsli"

// RubbleParticles::BossData と同じ並び
cbuffer Boss : register(b2)
{
    float bossZ;
    float shownZ;           // 遠くても見えるように、近づけて描く位置 (カメラからの距離)
    float squeeze;          // そのときに縮める割合
    uint bossID;

    float2 aimCenter;
    float aimRadius;        // 0 なら光らせない
    float cellSize;

    float2 breakCenter;
    float layerDepth;
    uint dugCount;

    uint countX;
    uint countY;
    uint layerCount;
    uint bossPadding;
};

// 下位8bit: マスの状態、次の8bit: ひびの深さ
StructuredBuffer<uint> cells : register(t1);

static const uint3 kGrains = uint3(4, 4, 8);
static const uint kCellParticles = kGrains.x * kGrains.y * kGrains.z;
static const uint kGalaxyRatio = 4;     // 銀河に使うのは、この数に1粒

bool IsSolid(int3 cell)
{
    if (any(cell < 0) || cell.x >= int(countX) || cell.y >= int(countY) || cell.z >= int(layerCount))
    {
        return false;
    }
    return (cells[(cell.z * countY + cell.y) * countX + cell.x] & 0xff) == kCellSolid;
}

// 外から見える粒か。中に埋まった粒は描かない
bool IsExposed(int3 cell, uint3 grain)
{
    const bool isRim = grain.x == 0 || grain.x == kGrains.x - 1 || grain.y == 0 || grain.y == kGrains.y - 1;
    return ((grain.z == 0 || (grain.z == 1 && isRim)) && !IsSolid(cell - int3(0, 0, 1)))
        || (grain.x == 0 && !IsSolid(cell - int3(1, 0, 0)))
        || (grain.x == kGrains.x - 1 && !IsSolid(cell + int3(1, 0, 0)))
        || (grain.y == 0 && !IsSolid(cell - int3(0, 1, 0)))
        || (grain.y == kGrains.y - 1 && !IsSolid(cell + int3(0, 1, 0)));
}

float3 GetCellCenter(int3 cell)
{
    return float3((cell.x + 0.5f - countX * 0.5f) * cellSize, (cell.y + 0.5f) * cellSize, bossZ + cell.z * layerDepth);
}

float3 GetWallColor(uint cellSeed, int3 cell, Lattice lattice)
{
    const float stripe = cell.z % 2 == 0 ? 1.25f : 0.6f;
    const float shade = (0.3f + 0.24f * Rand01(cellSeed)) * stripe;
    return shade * GetBevel(lattice) * float3(1.7f, 0.27f, 0.28f);
}

// 弾かれたときに、当たった所から広がる波 (0~1)
float Ripple(float3 center)
{
    const float d = distance(center.xy, rippleCenter.xy);
    const float x = (d - rippleTime * 70.0f) / 6.0f;
    return exp(-x * x) * exp(-rippleTime * 1.6f) * exp(-d / 60.0f);
}

void UpdateWall(uint id, int3 cell, Lattice lattice, uint cellSeed, float crack)
{
    float3 center = GetCellCenter(cell);
    const float ripple = Ripple(center);
    if (crack < 0.02f && ripple < 0.02f && !IsExposed(cell, lattice.grain))
    {
        Hide(id);
        return;
    }

    uint seed = Hash(cellSeed + 3u);
    const float cellRand = Rand01(seed);
    const float3 cellDir = RandDir(seed);
    const float3 cellAxis = RandDir(seed);
    center.z -= cellRand * 0.6f;

    const float shimmer = sin(center.x * 0.13f + time * 0.9f) * sin(center.y * 0.17f - time * 0.7f);
    float3 color = GetWallColor(cellSeed, cell, lattice) * (1.0f + 0.2f * shimmer);
    float glow = 0.1f + 0.1f * saturate(shimmer);

    // ひび: 割れてずれ、ブロックごと傾いて浮く。割れ目の奥は暗い
    const float3 offset = lattice.GetOffset() + GetCrackOffset(lattice, Hash(cellSeed + 7u), crack);
    const float4 q = QuatFromVector(cellAxis * 0.13f * crack);
    center += float3(cellDir.xy * 0.15f, -0.5f * abs(cellDir.z)) * crack;
    color *= 1.0f - crack * (lattice.grain.z == 0 ? 0.12f : 0.7f);

    // 弾かれた波。手前の層ほど大きく揺れる
    center.z -= ripple * 5.0f * exp(-float(max(cell.z - int(dugCount), 0)) * 0.6f);
    color += ripple * float3(0.9f, 0.45f, 0.25f);
    glow += ripple * 0.6f;

    // 狙い: 掘れる量が溜まっているときだけ光る
    if (aimRadius > 0.0f && cell.z <= int(dugCount))
    {
        const float away = distance(center.xy, aimCenter);
        if (away < aimRadius)
        {
            const float pulse = 0.75f + 0.25f * sin(time * 14.0f);
            const float rim = saturate((away - aimRadius + 4.0f) / 4.0f);
            color = lerp(color, kGold * GetBevel(lattice) * (0.5f + 0.7f * rim), 0.8f * pulse);
            glow = (0.2f + 0.6f * rim) * pulse;
            center += cellDir * sin(time * 40.0f + cellRand * kTwoPi) * 0.15f;
        }
    }

    // 遠くにあるうちから見えるよう、カメラを中心に縮めて近くに描く
    const float3 position = center + Rotate(q, offset);
    float3 shown;
    shown.x = cameraPosition.x * (1.0f - squeeze) + position.x * squeeze;
    shown.y = position.y * squeeze;
    shown.z = cameraPosition.z + shownZ + (position.z - bossZ) * squeeze;
    WriteBlock(id, shown, lattice.spacing * squeeze * NearFade(shown, 3.0f, 3.0f), color, glow, VectorFromQuat(q));
}

float3 GalaxyGoal(uint index, out float3 color)
{
    uint seed = Hash(index + 9u);
    const float h = Rand01(seed);
    const float arm = floor(Rand01(seed) * 3.0f);
    const float v = Rand01(seed) - 0.5f;
    const float lift = Rand01(seed) - 0.5f;
    const float r = 4.0f + 64.0f * pow(h, 0.7f);
    // 3本の腕。外側ほど遅れて、渦を巻いて見える
    const float a = arm * 2.0944f + v * v * v * 6.5f - r * 0.075f + time * 0.7f;
    const float thickness = 9.0f * exp(-r / 14.0f) + 1.5f;
    color = lerp(kGold * 1.1f, float3(0.45f, 0.5f, 1.0f), saturate(r / 60.0f));
    color = lerp(color, float3(1.0f, 0.3f, 0.35f), step(0.86f, Rand01(seed)) * 0.8f);
    return float3(cos(a) * r, 46.0f + sin(a) * r * 0.55f + lift * thickness, 105.0f + sin(a) * r * 0.75f - lift * thickness * 0.7f);
}

void StartGalaxy(uint index, inout float4 state, float3 cellCenter, float3 position, uint cellSeed)
{
    // 残った壁がブロックごとほどけ、後ろからプレイヤーを追い越していく
    uint seed = Hash(cellSeed + 61u);
    const float3 away = cellCenter - playerPosition;
    const float3 outward = away / max(length(away), 1.0f);
    velocities[index] = float3(outward.xy * RandRange(seed, 15.0f, 60.0f), RandRange(seed, 90.0f, 210.0f));
    velocities[index].y += RandRange(seed, 0.0f, 14.0f);
    centers[index] = position;
    uint grainSeed = Hash(index + 67u);
    state = float4(kModeGalaxy, 0.0f, state.z, RandRange(seed, 0.6f, 1.8f) + 0.6f * Rand01(grainSeed));
}

void UpdateGalaxy(uint index, uint id, inout float4 state, Lattice lattice)
{
    state.y += deltaTime;
    float3 position = centers[index];
    float3 goalColor;
    const float3 goal = GalaxyGoal(index, goalColor);
    const float gather = state.y - state.w;
    const bool isUsed = index % kGalaxyRatio == 0;
    if (gather < 0.0f || !isUsed)
    {
        position += velocities[index] * deltaTime;
    }
    else
    {
        position = lerp(position, goal, Approach(2.0f, deltaTime));
    }
    centers[index] = position;

    const float t = saturate(gather / 1.2f);
    // 銀河に使わない粒は、ほどけながら消える
    const float scale = isUsed ? lerp(lattice.spacing * 0.7f, 0.22f, t) : lattice.spacing * 0.7f * saturate(1.0f - state.y / 1.2f);
    uint seed = Hash(index + 71u);
    const float3 rotation = RandDir(seed) * (frac(state.y * 0.3f + Rand01(seed)) * kTwoPi - kTwoPi * 0.5f);
    WriteBlock(id, position, scale * NearFade(position, 3.0f, 6.0f), lerp(float3(0.9f, 0.18f, 0.14f), goalColor, t), lerp(0.2f, 0.45f, t), rotation);
}

[numthreads(128, 1, 1)]
void main(uint3 DTid : SV_DispatchThreadID)
{
    const uint index = DTid.x;
    if (index >= particleCount)
    {
        return;
    }
    const uint id = indexList[index];
    if (id == 0xffffffff)
    {
        return;
    }

    const uint cellIndex = index / kCellParticles;
    const uint grainIndex = index % kCellParticles;
    const int3 cell = int3(cellIndex % countX, (cellIndex / countX) % countY, cellIndex / (countX * countY));

    Lattice lattice;
    lattice.grain = uint3(grainIndex % kGrains.x, (grainIndex / kGrains.x) % kGrains.y, grainIndex / (kGrains.x * kGrains.y));
    lattice.count = kGrains;
    lattice.spacing = cellSize * 0.24f;     // マスより少し小さく組み、間に溝を作る

    float4 state = states[index];
    if (isReset != 0 || state.z != float(bossID))
    {
        state = float4(kModeWall, 0.0f, float(bossID), 0.0f);
    }
    const uint cellSeed = Hash(cellIndex * 7919u + bossID);

    if (state.x == kModeWall)
    {
        const uint value = cell.z < int(layerCount) ? cells[cellIndex] : kCellEmpty;
        const uint cellState = value & 0xff;
        const float3 center = GetCellCenter(cell);
        if (cellState == kCellEmpty)
        {
            Hide(id);
        }
        else if (cellState != kCellSolid)
        {
            Crumble config = { 22.0f, 2.2f, 0.0f, 0.0f, 0.0f };
            StartCrumble(index, state, center, breakCenter, false, cellSeed, config);
            stretches[id] = float3(0.0f, 0.0f, 0.0f);
        }
        else if (isClear != 0)
        {
            StartGalaxy(index, state, center, center + lattice.GetOffset(), cellSeed);
        }
        else
        {
            const float target = float((value >> 8) & 0xff) / 255.0f;
            state.w += (target - state.w) * Approach(10.0f, deltaTime);
            UpdateWall(id, cell, lattice, cellSeed, state.w);
        }
    }

    if (state.x == kModeGalaxy)
    {
        UpdateGalaxy(index, id, state, lattice);
    }
    else if (state.x > kModeWall && state.x < kModeGone)
    {
        Crumble config;
        config.gravity = 22.0f;
        config.push = 2.2f;
        config.chunkSeconds = 0.6f;
        config.grainSeconds = 1.3f;
        config.life = 2.4f;
        UpdateCrumble(index, id, state, lattice, cellSeed, config, GetWallColor(cellSeed, cell, lattice));
    }
    else if (state.x == kModeGone)
    {
        Hide(id);
    }
    states[index] = state;
}
