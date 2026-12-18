// 霧 (FogSystem) の共通定義
// グリッドはワールドのXZ平面。マス(x, y)の y はワールドの Z 方向
// 風(速度)は float2 = (ワールドX, ワールドZ) の向きで、単位はワールド単位/秒

// FogSystem.h の GPUConfig と同じ並び (Mesh/Fog/Fog.MS.hlsl にも同じものがある)
cbuffer FogConfig : register(b0)
{
    uint gridWidth;
    uint gridHeight;
    float cellSize;
    float deltaTime;

    float2 gridOrigin; // マス(0,0)の角のワールドXZ
    float planeY;
    float thickness;

    float3 playerPosition;
    float playerRadius;

    float3 playerVelocity;
    float forceRadius;

    float forceStrength;
    float velocityDissipation;
    float vorticity;
    float springStiffness;

    float particleDamping;
    float windInfluence;
    float windFollowRate;
    float pushRadiusScale;

    float4 fogColor;

    uint particleCount;
    float particleSize;
    float fogBottomY;
    float fogTopY;

    uint seed;
    float time;
    float particleVariation;
    float turbulence;

    float turbulenceScale;
    float turbulenceSpeed;
    float verticalScatter;
    float padding;

    int2 gridShift; // 前フレームからグリッドがずれたマス数
    float2 fogAreaOrigin; // 粒を置く範囲の角 (ワールドXZ)

    float2 fogAreaSize;
    float2 padding2;
};

// numthreads (FogSystem.cpp の kThreadGroupSize と合わせる)
#define FOG_THREADS 64

// ============================================================
// マス
// ============================================================

uint CellCount()
{
    return gridWidth * gridHeight;
}

int2 CellCoord(uint index)
{
    return int2(index % gridWidth, index / gridWidth);
}

uint CellIndex(int2 cell)
{
    return uint(cell.y) * gridWidth + uint(cell.x);
}

bool InGrid(int2 cell)
{
    return cell.x >= 0 && cell.y >= 0 && cell.x < int(gridWidth) && cell.y < int(gridHeight);
}

// マスの中心のワールドXZ
float2 CellCenterWorld(int2 cell)
{
    return gridOrigin + (float2(cell) + 0.5f) * cellSize;
}

// ワールドXZ → マスの座標 (マスの中心が整数になる)
float2 WorldToGrid(float2 worldXZ)
{
    return (worldXZ - gridOrigin) / cellSize - 0.5f;
}

// ============================================================
// 風・圧力の読み出し (端の扱い)
// ============================================================

// 範囲の外は開いている (壁ではない)
//   - 風: 端のマスの風がそのまま外へ続いているとみなす
//   - 圧力: 外は何もない空気なので0。溜まった空気は外へ抜けていける

int2 ClampCell(int2 cell)
{
    return clamp(cell, int2(0, 0), int2(gridWidth - 1, gridHeight - 1));
}

float2 ReadVelocity(StructuredBuffer<float2> velocity, int2 cell)
{
    return velocity[CellIndex(ClampCell(cell))];
}

float ReadPressure(StructuredBuffer<float> pressure, int2 cell)
{
    return InGrid(cell) ? pressure[CellIndex(cell)] : 0.0f;
}

// 範囲の端から何マス内側にいるか (外ならマイナス)
float DistanceFromGridEdge(float2 gridPosition)
{
    float2 fromMin = gridPosition + 0.5f;
    float2 fromMax = float2(gridWidth, gridHeight) - 0.5f - gridPosition;
    return min(min(fromMin.x, fromMin.y), min(fromMax.x, fromMax.y));
}

// マスの座標(小数)の風を、周りの4マスから補間して取る
float2 SampleVelocity(StructuredBuffer<float2> velocity, float2 gridPosition)
{
    gridPosition = clamp(gridPosition, float2(0.0f, 0.0f), float2(gridWidth - 1, gridHeight - 1));
    int2 base = int2(floor(gridPosition));
    base = min(base, int2(gridWidth - 2, gridHeight - 2));
    float2 t = gridPosition - float2(base);

    float2 v00 = velocity[CellIndex(base)];
    float2 v10 = velocity[CellIndex(base + int2(1, 0))];
    float2 v01 = velocity[CellIndex(base + int2(0, 1))];
    float2 v11 = velocity[CellIndex(base + int2(1, 1))];
    return lerp(lerp(v00, v10, t.x), lerp(v01, v11, t.x), t.y);
}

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
