// 霧の粒の描画 (MS): 粒をカメラに向いた四角形にする
static const uint THREAD_GROUP_SIZE = 64;
static const uint MS_GROUPS_PER_AS_THREAD = 16;

struct VertexOutput
{
    float4 position : SV_POSITION;
    float2 uv : UV0;
    uint instanceID : INSTANCE0;
};

// Compute/Fog/FogCommon.hlsli の FogConfig と同じ並び
cbuffer FogConfig : register(b0)
{
    uint gridWidth;
    uint gridHeight;
    float cellSize;
    float deltaTime;

    float2 gridOrigin;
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

cbuffer Camera : register(b1)
{
    float4x4 vpMatrix;
    float4x4 billboardMatrix;
};

StructuredBuffer<float3> positions : register(t0);

struct Payload
{
    uint threadID;
};

[outputtopology("triangle")]
[numthreads(THREAD_GROUP_SIZE, 1, 1)]
void main(
    in payload Payload asID,
    uint3 globalID : SV_DispatchThreadID,
    uint3 localID : SV_GroupThreadID,
    out vertices VertexOutput vertices[256],
    out indices uint3 triangles[128])
{
    const uint vertexCount = 4;
    const uint primitiveCount = 2;

    SetMeshOutputCounts(vertexCount * THREAD_GROUP_SIZE, primitiveCount * THREAD_GROUP_SIZE);

    const uint particleID = asID.threadID * (MS_GROUPS_PER_AS_THREAD * THREAD_GROUP_SIZE) + globalID.x;
    const uint vertexOffset = localID.x * vertexCount;
    const uint triangleOffset = localID.x * primitiveCount;

    triangles[triangleOffset + 0] = uint3(vertexOffset + 0, vertexOffset + 1, vertexOffset + 2);
    triangles[triangleOffset + 1] = uint3(vertexOffset + 1, vertexOffset + 3, vertexOffset + 2);

    const float2 corners[4] = { float2(-0.5f, 0.5f), float2(0.5f, 0.5f), float2(-0.5f, -0.5f), float2(0.5f, -0.5f) };
    const float2 uvs[4] = { float2(0.0f, 0.0f), float2(1.0f, 0.0f), float2(0.0f, 1.0f), float2(1.0f, 1.0f) };

    // 範囲外の粒は画面外に置く
    const bool valid = particleID < particleCount;
    float3 position = valid ? positions[particleID] : float3(0.0f, 0.0f, 0.0f);
    // 既存の粒(Quad.MS)と同じく mul(ベクトル, 行列) でカメラの右・上を取る
    float3 right = mul(float4(1.0f, 0.0f, 0.0f, 0.0f), billboardMatrix).xyz * particleSize;
    float3 up = mul(float4(0.0f, 1.0f, 0.0f, 0.0f), billboardMatrix).xyz * particleSize;

    [unroll]
    for (uint i = 0; i < vertexCount; ++i)
    {
        VertexOutput output;
        output.uv = uvs[i];
        output.instanceID = particleID;
        float3 world = position + right * corners[i].x + up * corners[i].y;
        output.position = valid ? mul(float4(world, 1.0f), vpMatrix) : float4(3.0f, 3.0f, 0.0f, 1.0f);
        vertices[vertexOffset + i] = output;
    }
}
