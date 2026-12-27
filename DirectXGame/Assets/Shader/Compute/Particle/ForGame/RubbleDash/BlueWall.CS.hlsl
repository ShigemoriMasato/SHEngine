// 青い壁。1マスを 4x4x4 の小さな立方体で組む
//   壁 : 遠くでばらばらのブロックが、集まって積み上がる。撃つと穴が開く所は、金色に光って震える
//   穴の周り : 残ったブロックにひびが入る
//   破片 : ブロックごと外れて落ち、割れながらプレイヤーに吸い込まれる (ぶつかって壊したときは飛び散る)
#include "Block.hlsli"

// RubbleParticles::BlueSlot と同じ並び
struct Slot
{
    float z;
    float gather;           // 0: 壁になっている ~ 1: 散っている
    float aimRadius;        // 撃つと穴が開く半径。0 なら光らせない
    uint id;                // 壁の番号。0 なら使っていない

    float2 breakCenter;
    uint countX;
    uint countY;

    uint layerCount;
    uint3 padding;
};

static const uint kSlotCount = 4;
static const uint kMaxCountX = 44;
static const uint kMaxCountY = 23;
static const uint kSlotCells = kMaxCountX * kMaxCountY * 3;
static const uint3 kGrains = uint3(4, 4, 4);
static const uint kCellParticles = kGrains.x * kGrains.y * kGrains.z;
static const float kSpacing = 0.235f;   // 1マス(1m)より少し小さく組み、間に溝を作る

cbuffer Slots : register(b2)
{
    Slot slots[kSlotCount];
};

// 下位8bit: マスの状態、次の8bit: ひびの深さ
StructuredBuffer<uint> cells : register(t1);

bool IsSolid(uint slotIndex, int3 cell)
{
    const Slot slot = slots[slotIndex];
    if (any(cell < 0) || cell.x >= int(slot.countX) || cell.y >= int(slot.countY) || cell.z >= int(slot.layerCount))
    {
        return false;
    }
    return (cells[slotIndex * kSlotCells + (cell.z * slot.countY + cell.y) * slot.countX + cell.x] & 0xff) == kCellSolid;
}

// 外から見える粒か。中に埋まった粒は描かない
bool IsExposed(uint slotIndex, int3 cell, uint3 grain)
{
    // 手前の面は、マスごとに出っ張りが違うので、縁が見える
    const bool isRim = grain.x == 0 || grain.x == kGrains.x - 1 || grain.y == 0 || grain.y == kGrains.y - 1;
    return ((grain.z == 0 || (grain.z <= 2 && isRim)) && !IsSolid(slotIndex, cell - int3(0, 0, 1)))
        || (grain.x == 0 && !IsSolid(slotIndex, cell - int3(1, 0, 0)))
        || (grain.x == kGrains.x - 1 && !IsSolid(slotIndex, cell + int3(1, 0, 0)))
        || (grain.y == 0 && !IsSolid(slotIndex, cell - int3(0, 1, 0)))
        || (grain.y == kGrains.y - 1 && !IsSolid(slotIndex, cell + int3(0, 1, 0)));
}

float3 GetWallColor(uint cellSeed, Lattice lattice)
{
    const float shade = 0.3f + 0.26f * Rand01(cellSeed);
    return shade * GetBevel(lattice) * float3(0.62f, 0.92f, 1.5f);
}

void UpdateWall(uint id, uint slotIndex, int3 cell, Lattice lattice, uint cellSeed, float crack)
{
    const Slot slot = slots[slotIndex];
    const bool isApart = slot.gather > 0.0f;
    // ひびの入ったブロックは、割れ目の奥も見える
    if (!isApart && crack < 0.02f && !IsExposed(slotIndex, cell, lattice.grain))
    {
        Hide(id);
        return;
    }

    uint seed = Hash(cellSeed + 3u);
    const float cellRand = Rand01(seed);
    const float3 cellDir = RandDir(seed);
    const float3 cellAxis = RandDir(seed);

    float3 center = float3(cell.x + 0.5f - slot.countX * 0.5f, cell.y + 0.5f, slot.z + cell.z);
    // マスごとに、手前へ不ぞろいに出っ張らせる
    center.z -= cellRand * 0.45f;

    const float shimmer = sin(center.x * 0.45f + time * 1.7f) * sin(center.y * 0.6f - time * 1.3f + slot.id);
    float3 color = GetWallColor(cellSeed, lattice) * (1.0f + 0.2f * shimmer);
    float glow = 0.08f + 0.08f * saturate(shimmer);

    // ひび: 割れてずれ、ブロックごと傾いて浮く。割れ目の奥は暗い
    float3 offset = lattice.GetOffset() + GetCrackOffset(lattice, Hash(cellSeed + 7u), crack);
    float3 rotation = cellAxis * 0.16f * crack;
    center += float3(cellDir.xy * 0.05f, -0.16f * abs(cellDir.z)) * crack;
    color *= 1.0f - crack * (lattice.grain.z == 0 ? 0.12f : 0.7f);

    // 狙い: 撃つ前から、穴が開く範囲のブロックが金色に光って震える
    if (slot.aimRadius > 0.0f)
    {
        const float away = distance(center.xy, playerPosition.xy);
        if (away < slot.aimRadius)
        {
            const float pulse = 0.75f + 0.25f * sin(time * 14.0f);
            const float rim = saturate((away - slot.aimRadius + 1.6f) / 1.6f);
            color = lerp(color, kGold * GetBevel(lattice) * (0.5f + 0.75f * rim), 0.8f * pulse);
            glow = (0.2f + 0.6f * rim) * pulse;
            center += cellDir * sin(time * 40.0f + cellRand * kTwoPi) * 0.06f;
        }
    }

    // ばらばらのブロックが、回りながら少しずつ遅れて集まる
    const float apart = saturate(slot.gather * 1.7f - cellRand * 0.7f);
    float scale = lattice.spacing;
    if (apart > 0.0f)
    {
        const float swing = apart * apart;
        center += cellDir * float3(30.0f, 22.0f, 40.0f) * swing + float3(0.0f, 10.0f * swing, 0.0f);
        rotation += cellAxis * 5.0f * apart;
        scale *= 1.0f - swing * swing;
        offset *= 1.0f - swing * swing;
    }

    const float4 q = QuatFromVector(rotation);
    const float3 position = center + Rotate(q, offset);
    WriteBlock(id, position, scale * NearFade(position, 3.0f, 2.0f), color, glow, VectorFromQuat(q));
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
    const uint slotIndex = index / (kSlotCells * kCellParticles);
    if (id == 0xffffffff || slotIndex >= kSlotCount)
    {
        return;
    }

    const Slot slot = slots[slotIndex];
    const uint cellIndex = (index / kCellParticles) % kSlotCells;
    const uint grainIndex = index % kCellParticles;

    Lattice lattice;
    lattice.grain = uint3(grainIndex % kGrains.x, (grainIndex / kGrains.x) % kGrains.y, grainIndex / (kGrains.x * kGrains.y));
    lattice.count = kGrains;
    lattice.spacing = kSpacing;

    float4 state = states[index];
    const bool isCrumbling = state.x > kModeWall && state.x < kModeGone;
    if (isReset != 0 || (!isCrumbling && state.z != float(slot.id)))
    {
        // 別の壁になった。崩れている途中の破片は、消えるまで待ってから次の壁に加わる
        state = float4(kModeWall, 0.0f, float(slot.id), 0.0f);
    }
    const uint cellSeed = Hash(cellIndex * 7919u + uint(state.z));

    if (state.x == kModeWall)
    {
        const int3 cell = int3(cellIndex % max(slot.countX, 1), (cellIndex / max(slot.countX, 1)) % max(slot.countY, 1), cellIndex / max(slot.countX * slot.countY, 1));
        const uint value = slot.id != 0 && cell.z < int(slot.layerCount) ? cells[slotIndex * kSlotCells + cellIndex] : kCellEmpty;
        const uint cellState = value & 0xff;
        if (cellState == kCellSolid)
        {
            const float target = float((value >> 8) & 0xff) / 255.0f;
            state.w += (target - state.w) * Approach(10.0f, deltaTime);
            UpdateWall(id, slotIndex, cell, lattice, cellSeed, state.w);
        }
        else if (cellState == kCellEmpty)
        {
            Hide(id);
        }
        else
        {
            const float3 center = float3(cell.x + 0.5f - slot.countX * 0.5f, cell.y + 0.5f, slot.z + cell.z);
            Crumble config = { 30.0f, 1.0f, 0.0f, 0.0f, 0.0f };
            StartCrumble(index, state, center, slot.breakCenter, cellState == kCellAbsorbed, cellSeed, config);
            // 同じマスの粒の向きをそろえてから崩す
            stretches[id] = float3(0.0f, 0.0f, 0.0f);
        }
    }

    if (state.x > kModeWall && state.x < kModeGone)
    {
        Crumble config;
        const bool isAbsorbed = state.w > 0.5f;
        config.gravity = 30.0f;
        config.push = 1.0f;
        // 吸い込む物は、手元に戻る時間に合わせて早く割る
        config.chunkSeconds = isAbsorbed ? 0.26f : 0.55f;
        config.grainSeconds = isAbsorbed ? 0.46f : 1.1f;
        config.life = 1.9f;
        UpdateCrumble(index, id, state, lattice, cellSeed, config, GetWallColor(cellSeed, lattice));
    }
    else if (state.x == kModeGone)
    {
        Hide(id);
    }
    states[index] = state;
}
