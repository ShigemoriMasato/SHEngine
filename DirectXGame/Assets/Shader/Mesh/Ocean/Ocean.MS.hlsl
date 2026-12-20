// 海の粒の描画 (MS): カメラを向いた四角形を、画面上で動いている向きに引き伸ばす
// 海面の粒と飛沫の両方で使う
static const uint THREAD_GROUP_SIZE = 64;
static const uint MS_GROUPS_PER_AS_THREAD = 16;

struct VertexOutput
{
    float4 position : SV_POSITION;
    float2 uv : UV0;
    nointerpolation float4 color : COLOR0;
};

// OceanSystem.h の DrawConfig と同じ並び
cbuffer DrawConfig : register(b0)
{
    uint particleCount;
    float stretch; // 何秒分の移動を長さにするか
    float maxStretch; // 長さの上限 (大きさの何倍か)
    float padding;
};

cbuffer Camera : register(b1)
{
    float4x4 vpMatrix;
    float4x4 billboardMatrix;
};

StructuredBuffer<float4> positions : register(t0); // xyz: 位置, w: 大きさ
StructuredBuffer<float4> velocities : register(t1);
StructuredBuffer<float4> colors : register(t2);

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

    float4 particle = particleID < particleCount ? positions[particleID] : float4(0.0f, 0.0f, 0.0f, 0.0f);
    // 消えている粒は画面外に置く
    const bool valid = particle.w > 1e-5f;

    float3 right = float3(0.0f, 0.0f, 0.0f);
    float3 up = float3(0.0f, 0.0f, 0.0f);
    float4 color = float4(0.0f, 0.0f, 0.0f, 0.0f);
    if (valid)
    {
        color = colors[particleID];

        // カメラの右・上から見た速度。奥行き方向の動きは画面上では動かないので、自然に伸びなくなる
        float3 cameraRight = mul(float4(1.0f, 0.0f, 0.0f, 0.0f), billboardMatrix).xyz;
        float3 cameraUp = mul(float4(0.0f, 1.0f, 0.0f, 0.0f), billboardMatrix).xyz;
        float3 velocity = velocities[particleID].xyz;
        float2 screenVelocity = float2(dot(velocity, cameraRight), dot(velocity, cameraUp));
        float speed = length(screenVelocity);
        float2 direction = speed > 1e-4f ? screenVelocity / speed : float2(0.0f, 1.0f);

        // 上を速度の向きへ回し、右も同じだけ回す (裏返らないので、裏面カリングされない)
        up = (cameraRight * direction.x + cameraUp * direction.y) * (particle.w + min(speed * stretch, particle.w * maxStretch));
        right = (cameraRight * direction.y - cameraUp * direction.x) * particle.w;
    }

    [unroll]
    for (uint i = 0; i < vertexCount; ++i)
    {
        VertexOutput output;
        output.uv = corners[i] + 0.5f;
        output.color = color;
        float3 world = particle.xyz + right * corners[i].x + up * corners[i].y;
        output.position = valid ? mul(float4(world, 1.0f), vpMatrix) : float4(3.0f, 3.0f, 0.0f, 1.0f);
        vertices[vertexOffset + i] = output;
    }
}
