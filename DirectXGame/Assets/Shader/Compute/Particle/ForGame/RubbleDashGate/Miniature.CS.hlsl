// ミニゲーム「突っ切る」のミニチュア (RubbleDashMiniature)
//   奥 : 赤い壁    手前 : 青い壁2枚    中心の周り : 金色の瓦礫の輪    全体 : 漂う破片
// 形は半径 1 の大きさで決め、最後に radius 倍する。中心は床、+Z が壁のある向き
// 前のフレームの状態は使わず、集まった割合 (gather) と時刻だけから、粒の場所を毎フレーム求める
#include "../RubbleDash/Block.hlsli"

// RubbleDashMiniature::GPUConfig と同じ並び
cbuffer Miniature : register(b2)
{
    float3 origin;
    float radius;

    float yaw;
    float gather;   // 0: 散って見えない / 1: 形になった
    float seconds;
    float miniaturePadding;
};

// 粒の数。RubbleDashMiniature.cpp と合わせる
static const uint3 kCellCount = uint3(6, 6, 6);
static const uint kCellGrains = 6 * 6 * 6;
static const uint3 kBlueSize = uint3(14, 5, 1);
static const uint3 kRedSize = uint3(16, 8, 3);
static const uint kBlueCells = 14 * 5;
static const uint kRedCells = 16 * 8 * 3;
static const uint3 kPieceCount = uint3(4, 4, 4);
static const uint kPieceGrains = 4 * 4 * 4;
static const uint kPieces = 160;

static const uint kPieceStart = (kBlueCells * 2 + kRedCells) * kCellGrains;
static const uint kDebrisStart = kPieceStart + kPieces * kPieceGrains;

static const float kCellSize = 0.075f;
static const float kWallRoll = -0.24f;  // 壁の傾き。右下がり

// 形になったときの粒
struct Shape
{
    float3 position;
    float4 rotation;
    float size;
    float3 color;
    float glow;
    float delay;    // 集まる順番 (0: 最初 / 1: 最後)
};

float4 AxisRotation(float3 axis, float angle)
{
    return float4(axis * sin(angle * 0.5f), cos(angle * 0.5f));
}

Lattice MakeLattice(uint grainIndex, uint3 count, float size)
{
    Lattice lattice;
    lattice.grain = uint3(grainIndex % count.x, (grainIndex / count.x) % count.y, grainIndex / (count.x * count.y));
    lattice.count = count;
    lattice.spacing = size / count.x;
    return lattice;
}

Shape MakeWall(uint index)
{
    uint cellIndex = index / kCellGrains;
    float3 center;
    float3 color;
    uint3 size;
    uint wall;
    if (cellIndex < kBlueCells * 2)
    {
        wall = cellIndex / kBlueCells;
        cellIndex %= kBlueCells;
        size = kBlueSize;
        center = wall == 0 ? float3(0.04f, 0.36f, 0.42f) : float3(0.05f, 0.53f, 0.55f);
        color = float3(0.34f, 0.52f, 0.86f);
    }
    else
    {
        wall = 2;
        cellIndex -= kBlueCells * 2;
        size = kRedSize;
        center = float3(0.06f, 0.74f, 0.70f);
        color = float3(0.92f, 0.15f, 0.15f);
    }
    const uint3 cell = uint3(cellIndex % size.x, (cellIndex / size.x) % size.y, cellIndex / (size.x * size.y));
    uint cellSeed = Hash(cellIndex + wall * 1000u + 1u);

    // マスの間に溝を空け、出っ張りをマスごとに変えて、積まれたブロックに見せる
    const Lattice lattice = MakeLattice(index % kCellGrains, kCellCount, kCellSize * 0.93f);
    float3 local = (float3(cell) + 0.5f - float3(size) * 0.5f) * kCellSize + lattice.GetOffset();
    local.z += RandRange(cellSeed, -0.008f, 0.008f);

    Shape shape;
    shape.rotation = AxisRotation(float3(0.0f, 0.0f, 1.0f), kWallRoll);
    shape.position = center + Rotate(shape.rotation, local);
    // 宙に浮いて、ゆっくり上下する
    shape.position.y += 0.012f * sin(seconds * 0.7f + wall * 2.1f);
    shape.size = lattice.spacing;
    shape.color = color * RandRange(cellSeed, 0.8f, 1.1f) * GetBevel(lattice);
    shape.glow = wall == 2 ? 0.16f : 0.08f;
    // 下から積み上がる。赤い壁は最後
    shape.delay = saturate(0.15f * wall + 0.4f * (cell.y + 0.5f) / size.y + 0.25f * Rand01(cellSeed));
    return shape;
}

// インタラクトエリアの周りを回る瓦礫。水平な輪と、傾いた輪の2本
Shape MakePiece(uint index)
{
    const uint piece = index / kPieceGrains;
    uint seed = Hash(piece + 5000u);
    const bool isTilted = piece % 3 == 0;

    const float angle = Rand01(seed) * kTwoPi + seconds * (isTilted ? -0.45f : 0.35f);
    const float distance = (isTilted ? 0.39f : 0.34f) + RandRange(seed, -0.025f, 0.025f);
    float3 center = float3(cos(angle), 0.0f, sin(angle)) * distance;
    center.y = RandRange(seed, -0.02f, 0.02f);
    if (isTilted)
    {
        center = Rotate(AxisRotation(float3(0.0f, 0.0f, 1.0f), -0.42f), center);
    }
    center.y += isTilted ? 0.22f : 0.11f;

    const float3 axis = RandDir(seed);
    const float turn = Rand01(seed) * kTwoPi + seconds * RandRange(seed, 0.6f, 1.6f);
    const Lattice lattice = MakeLattice(index % kPieceGrains, kPieceCount, RandRange(seed, 0.018f, 0.045f));

    Shape shape;
    shape.rotation = AxisRotation(axis, turn);
    shape.position = center + Rotate(shape.rotation, lattice.GetOffset());
    shape.size = lattice.spacing;
    shape.color = kGold * RandRange(seed, 0.8f, 1.1f);
    shape.glow = 0.25f;
    shape.delay = 0.5f * Rand01(seed);

    // 角を所々欠けさせて、割れた瓦礫に見せる
    uint grainSeed = Hash(index + 1u);
    const bool3 isEnd = or(lattice.grain == 0, lattice.grain == lattice.count - 1);
    if (all(isEnd) && Rand01(grainSeed) < 0.5f)
    {
        shape.size = 0.0f;
    }
    return shape;
}

Shape MakeDebris(uint index)
{
    uint seed = Hash(index + 9000u);
    Shape shape;
    shape.position = float3(RandRange(seed, -0.85f, 1.0f), RandRange(seed, 0.02f, 1.2f), RandRange(seed, -0.35f, 1.0f));
    shape.position += RandDir(seed) * 0.03f * sin(seconds * RandRange(seed, 0.2f, 0.6f) + Rand01(seed) * kTwoPi);
    shape.rotation = AxisRotation(RandDir(seed), Rand01(seed) * kTwoPi + seconds * RandRange(seed, 0.2f, 1.0f));
    // ほとんどは細かく、たまに大きい破片を混ぜる
    const float big = Rand01(seed);
    shape.size = 0.0025f + 0.012f * big * big * big * big;
    // 奥ほど赤い破片が多い
    const float kind = Rand01(seed);
    const float red = saturate(shape.position.z) * 0.7f;
    shape.color = kind < red ? float3(0.92f, 0.15f, 0.15f) : (kind < 0.8f ? float3(0.34f, 0.52f, 0.86f) : kGold);
    shape.glow = 0.15f;
    shape.delay = Rand01(seed);
    return shape;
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

    Shape shape;
    if (index < kPieceStart)
    {
        shape = MakeWall(index);
    }
    else if (index < kDebrisStart)
    {
        shape = MakePiece(index - kPieceStart);
    }
    else
    {
        shape = MakeDebris(index - kDebrisStart);
    }

    // 粒ごとに少しずつ遅らせて集める。gather が 1 になれば、全部の粒が着く
    uint seed = Hash(index + 20000u);
    const float delay = saturate(shape.delay * 0.85f + 0.15f * Rand01(seed));
    const float arrive = smoothstep(0.0f, 1.0f, saturate(gather * 2.0f - delay));
    if (arrive <= 0.0f || shape.size <= 0.0f)
    {
        Hide(id);
        return;
    }

    // 1. 散っている場所から、形の場所へ
    const float3 scattered = float3(0.0f, 0.45f, 0.3f) + RandDir(seed) * float3(1.3f, 0.8f, 1.3f) * RandRange(seed, 0.6f, 1.0f);
    float3 position = lerp(scattered, shape.position, arrive);
    // 2. 中心の周りを回り込みながら集まる
    const float4 swirl = AxisRotation(float3(0.0f, 1.0f, 0.0f), (1.0f - arrive) * 2.6f);
    position = Rotate(swirl, position);
    // 3. 転がりながら来て、着くと向きがそろう
    const float4 tumble = AxisRotation(RandDir(seed), (1.0f - arrive) * RandRange(seed, 3.0f, 9.0f));
    float4 rotation = QuatMul(swirl, QuatMul(tumble, shape.rotation));

    // 4. ワールドに置く
    const float4 facing = AxisRotation(float3(0.0f, 1.0f, 0.0f), yaw);
    position = origin + Rotate(facing, position) * radius;
    rotation = QuatMul(facing, rotation);
    WriteBlock(id, position, shape.size * radius * saturate(arrive * 5.0f), shape.color, shape.glow, VectorFromQuat(rotation));
}
