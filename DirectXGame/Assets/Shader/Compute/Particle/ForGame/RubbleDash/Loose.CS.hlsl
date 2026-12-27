// 漂っている金色の瓦礫。角の欠けたブロックを 3x3x3 の小さな立方体で組み、形を保ったまま回す
// 拾われると、ばらけてプレイヤーに吸い込まれる
// states: x=1なら吸い込まれている y=吸い込まれ始めてからの秒数 z=気付いている「拾われた回数」
#include "Block.hlsli"

// RubbleParticles::LooseData と同じ並び
struct Loose
{
    float3 position;
    float size;
    float seed;
    uint eatenCount;
    float2 padding;
};
StructuredBuffer<Loose> loose : register(t1);

static const uint3 kGrains = uint3(3, 3, 3);
static const uint kPieceParticles = kGrains.x * kGrains.y * kGrains.z;
static const float kAbsorbSeconds = 0.4f;

[numthreads(128, 1, 1)]
void main(uint3 DTid : SV_DispatchThreadID)
{
    const uint index = DTid.x;
    if (index >= particleCount)
    {
        return;
    }
    const uint id = indexList[index];
    const uint pieceIndex = index / kPieceParticles;
    if (id == 0xffffffff)
    {
        return;
    }

    const Loose piece = loose[pieceIndex];
    const uint grainIndex = index % kPieceParticles;
    Lattice lattice;
    lattice.grain = uint3(grainIndex % kGrains.x, (grainIndex / kGrains.x) % kGrains.y, grainIndex / (kGrains.x * kGrains.y));
    lattice.count = kGrains;
    lattice.spacing = piece.size * 1.5f / kGrains.x;

    float4 state = states[index];
    if (isReset != 0)
    {
        state = float4(0.0f, 0.0f, float(piece.eatenCount), 0.0f);
    }
    else if (state.x == 0.0f && state.z != float(piece.eatenCount))
    {
        // 拾われた。瓦礫そのものはもう奥へ移っているので、粒は今の場所から吸い込まれていく
        state = float4(1.0f, 0.0f, float(piece.eatenCount), 0.0f);
    }

    if (state.x == 1.0f)
    {
        state.y += deltaTime;
        float3 position = positions[id];
        float3 unused;
        const bool arrived = RushToPlayer(position, state.y * 0.3f, 1.2f, unused);
        if (arrived || state.y > kAbsorbSeconds || scales[id] <= 0.0f)
        {
            state.x = 0.0f;
        }
        const float t = saturate(state.y / kAbsorbSeconds);
        WriteBlock(id, position, 0.2f * (1.0f - 0.6f * t), lerp(kGold, kWhite, t), 0.3f + 0.4f * t, stretches[id]);
        states[index] = state;
        return;
    }
    states[index] = state;

    // 角を所々欠けさせて、割れた瓦礫に見せる
    uint grainSeed = Hash(index + 1u);
    const uint3 isEnd = uint3(lattice.grain != uint3(1, 1, 1));
    const uint ends = isEnd.x + isEnd.y + isEnd.z;
    const float missing = ends == 3 ? 0.4f : (ends == 2 ? 0.12f : 0.0f);
    // 芯は外から見えないので描かない
    if (ends == 0 || Rand01(grainSeed) < missing)
    {
        Hide(id);
        return;
    }

    uint pieceSeed = Hash(pieceIndex + 1u);
    const float3 axis = RandDir(pieceSeed);
    const float turn = frac(time * RandRange(pieceSeed, 0.15f, 0.4f) + piece.seed);
    const float4 q = QuatFromVector(axis * (turn * 2.0f - 1.0f) * kTwoPi * 0.5f);

    const float3 position = piece.position + Rotate(q, lattice.GetOffset());
    const float far = saturate((looseLength - piece.position.z) / 40.0f);
    const float shown = looseVisible * far * NearFade(piece.position, 5.0f, 6.0f);
    const float shade = 0.75f + 0.35f * Rand01(grainSeed);
    WriteBlock(id, lerp(piece.position, position, shown), lattice.spacing * 0.97f * shown, kGold * shade, 0.22f, VectorFromQuat(q));
}
