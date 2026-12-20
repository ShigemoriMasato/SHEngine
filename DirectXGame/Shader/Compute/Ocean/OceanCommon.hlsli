// 海 (OceanSystem) の共通定義
//   海面 : XZ平面の格子。1マスに (水面の高さのずれ, 上下の速さ, 泡) を持つ
//   飛沫 : 自由に飛ぶ粒
//   物体 : 水を動かすカプセル。位置だけでなく速度も持ち、水を引きずる
// 長さはワールド単位、速度はワールド単位/秒

// OceanSystem.h の GPUConfig と同じ並び
cbuffer OceanConfig : register(b0)
{
    uint gridSize; // 格子の1辺のマス数
    float cellSize;
    float deltaTime;
    float time;

    float2 center; // 海の中心 (ワールドXZ)
    float waterLevel; // 静かなときの水面の高さ
    float waveSpeed;

    float waveDamping;
    float waveRestore;
    float swellHeight;
    float swellLength;

    float swellSpeed;
    float revealRadius; // 出現している半径
    float areaRadius; // 海の半径
    float edgeFade;

    float bodyPush;
    float bodyPushRange;
    float maxWaveHeight;
    float foamGain;

    float foamDecay;
    uint surfaceCount;
    float surfaceSize;
    float surfaceSpring;

    float surfaceDamping;
    float surfaceDrag;
    float surfaceSlope;
    float surfaceTurbulence;

    float3 deepColor;
    float spraySize;

    float3 crestColor;
    float sprayLife;

    float3 foamColor;
    float gravity;

    float sprayDrag;
    float sprayTurbulence;
    float turbulenceScale;
    float sprayFriction;

    uint sprayCount;
    uint emitOffset; // 今フレームに出す最初の番号 (古い粒から上書きする)
    uint emitCount;
    uint seed;

    float splashUp;
    float splashOut;
    float splashCarry;
    float splashRandom;

    float2 currentOffset; // 海流で流れた距離
    float impactStrength;
    uint bodyCount;
};

// OceanSystem.h の GPUBody / kMaxBodies と合わせる
#define OCEAN_MAX_BODIES 16
struct OceanBody
{
    float3 start;
    float radius;
    float3 end;
    uint splashCount; // 水面を横切ったしぶきの数
    float3 startVelocity;
    uint dripCount; // 体から流れ落ちる水の数
    float3 endVelocity;
    float padding;
};
cbuffer OceanBodies : register(b1)
{
    OceanBody bodies[OCEAN_MAX_BODIES];
};

// numthreads (OceanSystem.cpp の kThreadGroupSize と合わせる)
#define OCEAN_THREADS 128

static const float PI = 3.14159265f;
// 飛沫が水面を叩く強さは整数で足し合わせる (float の InterlockedAdd がないため)
static const float IMPULSE_SCALE = 256.0f;

// ============================================================
// 乱数
// ============================================================

uint Pcg(uint value)
{
    uint state = value * 747796405u + 2891336453u;
    uint word = ((state >> ((state >> 28u) + 4u)) ^ state) * 277803737u;
    return (word >> 22u) ^ word;
}

// 0～1 の乱数。呼ぶたびに state が進む
float Random01(inout uint state)
{
    state = Pcg(state);
    return float(state) / 4294967296.0f;
}

float3 RandomDirection(inout uint state)
{
    float z = Random01(state) * 2.0f - 1.0f;
    float phi = Random01(state) * 2.0f * PI;
    float r = sqrt(saturate(1.0f - z * z));
    return float3(r * cos(phi), r * sin(phi), z);
}

// ============================================================
// 流れ
// ============================================================

// 渦を巻く流れ (ABC flow)。式の形から湧き出しも吸い込みもないので、粒が1点に集まらない
// ノイズの差分を取る curl noise と同じ性質で、sin/cos だけで済む
float3 AbcFlow(float3 p)
{
    return float3(sin(p.z) + cos(p.y), sin(p.x) + cos(p.z), sin(p.y) + cos(p.x));
}

// 大きさの違う渦を3つ重ねる。軸を入れ替えて、格子状の模様が見えないようにする
float3 Turbulence(float3 position)
{
    float3 p = position * turbulenceScale;
    float3 flow = AbcFlow(p + time * float3(0.31f, 0.23f, 0.17f));
    flow += AbcFlow(p.yzx * 2.17f - time * float3(0.41f, 0.53f, 0.37f)).zxy * 0.6f;
    flow += AbcFlow(p.zxy * 4.61f + time * float3(0.73f, 0.67f, 0.89f)).yzx * 0.35f;
    return flow;
}

// ============================================================
// 海面
// ============================================================

uint CellIndex(int2 cell)
{
    cell = clamp(cell, 0, int(gridSize) - 1);
    return uint(cell.y) * gridSize + uint(cell.x);
}

// マスの中心のワールドXZ
float2 CellCenter(uint index)
{
    float2 cell = float2(index % gridSize, index / gridSize);
    return center + (cell + 0.5f - 0.5f * float(gridSize)) * cellSize;
}

// ワールドXZ → マスの座標 (マスの中心が整数になる)
float2 WorldToGrid(float2 xz)
{
    return (xz - center) / cellSize + 0.5f * float(gridSize) - 0.5f;
}

// 周りの4マスから補間して取る
float3 SampleState(StructuredBuffer<float3> state, float2 xz)
{
    float2 grid = WorldToGrid(xz);
    int2 base = int2(floor(grid));
    float2 t = saturate(grid - float2(base));
    float3 bottom = lerp(state[CellIndex(base)], state[CellIndex(base + int2(1, 0))], t.x);
    float3 top = lerp(state[CellIndex(base + int2(0, 1))], state[CellIndex(base + int2(1, 1))], t.x);
    return lerp(bottom, top, t.y);
}

// 何もしなくても揺れているうねり (高さ)
float Swell(float2 xz)
{
    float k = 2.0f * PI / max(swellLength, 0.01f);
    float t = time * swellSpeed;
    float h = 0.45f * sin(dot(xz, float2(0.86f, 0.51f)) * k + t);
    h += 0.28f * sin(dot(xz, float2(-0.37f, 0.93f)) * k * 1.63f + t * 1.28f + 1.7f);
    h += 0.17f * sin(dot(xz, float2(0.98f, -0.20f)) * k * 2.71f + t * 1.65f + 4.1f);
    h += 0.10f * sin(dot(xz, float2(-0.71f, -0.70f)) * k * 4.37f + t * 2.09f + 2.9f);
    return h * swellHeight;
}

// 海が見えている度合い。縁と、まだ出現していない所で 0 になる
float AreaFade(float2 xz)
{
    float edge = min(revealRadius, areaRadius) - length(xz - center);
    return smoothstep(0.0f, 1.0f, saturate(edge / max(edgeFade, 0.01f)));
}

// ============================================================
// 物体 (カプセル)
// ============================================================

struct BodyContact
{
    float3 axisPoint; // 軸の上で一番近い点
    float3 normal; // 軸から外へ向かう向き
    float gap; // 表面までの距離 (中なら負)
    float3 velocity; // 一番近い点の速度
};

BodyContact ContactBody(OceanBody body, float3 position)
{
    float3 axis = body.end - body.start;
    float t = saturate(dot(position - body.start, axis) / max(dot(axis, axis), 1e-6f));

    BodyContact contact;
    contact.axisPoint = body.start + axis * t;
    contact.velocity = lerp(body.startVelocity, body.endVelocity, t);
    float3 away = position - contact.axisPoint;
    float distance = length(away);
    contact.normal = distance > 1e-4f ? away / distance : float3(0.0f, 1.0f, 0.0f);
    contact.gap = distance - body.radius;
    return contact;
}
