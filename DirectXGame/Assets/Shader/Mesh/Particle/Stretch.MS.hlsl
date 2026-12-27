// 粒ごとの向きに引き伸ばせるビルボード。速く動く粒を、光の筋に見せる
// AS と t0~t3, b0, b1 は Quad.MS.hlsl と同じ。t4 に粒の rotations (引き伸ばす向きと長さ。ワールド) を追加する
// 長さが 0 の粒は、ふつうの正方形になる
static const uint THREAD_GROUP_SIZE = 64;
static const uint MS_GROUPS_PER_AS_THREAD = 16;

struct VertexOutput
{
    float4 position : SV_POSITION;
    float2 uv : UV0;
    uint instanceID : INSTANCE0;
};

StructuredBuffer<float3> positions : register(t0);
StructuredBuffer<float> scales : register(t1);
StructuredBuffer<uint> parentIndices : register(t2);
StructuredBuffer<float4x4> parentMatrices : register(t3);
StructuredBuffer<float3> stretches : register(t4);

cbuffer MaxNum : register(b0)
{
    int maxNum;
};
cbuffer Camera : register(b1)
{
    float4x4 vpMatrix;
    float4x4 billboardMatrix;
};

struct Payload
{
    uint threadID;
};

// 粒の両端と、画面上の軸を求める。描かないものは false
bool EvaluateParticle(uint threadID, out float3 head, out float3 tail, out float3 along, out float3 side)
{
    head = tail = along = side = float3(0.0f, 0.0f, 0.0f);
    if (threadID >= uint(maxNum) || scales[threadID] < 1e-4f)
    {
        return false;
    }

    float3 center = positions[threadID];
    if (parentIndices[threadID] != 0xffffffff)
    {
        center = mul(float4(center, 1.0f), parentMatrices[parentIndices[threadID]]).xyz;
    }

    const float halfSize = scales[threadID] * 0.5f;
    const float3 right = billboardMatrix[0].xyz;
    const float3 up = billboardMatrix[1].xyz;
    head = tail = center;
    along = right * halfSize;
    side = up * halfSize;

    const float3 stretch = stretches[threadID];
    if (dot(stretch, stretch) < 1e-6f)
    {
        return true;
    }

    const float3 a = center - stretch * 0.5f;
    const float3 b = center + stretch * 0.5f;
    const float4 clipA = mul(float4(a, 1.0f), vpMatrix);
    const float4 clipB = mul(float4(b, 1.0f), vpMatrix);
    // カメラの後ろへ回り込む粒は、画面いっぱいに伸びてしまうので描かない
    if (min(clipA.w, clipB.w) < 0.5f)
    {
        return false;
    }
    // 画面上での向き (縦横比と視野の分を戻す)
    const float2 viewScale = float2(length(mul(float4(right, 0.0f), vpMatrix).xy), length(mul(float4(up, 0.0f), vpMatrix).xy));
    const float2 direction = (clipB.xy / clipB.w - clipA.xy / clipA.w) / max(viewScale, 1e-4f);
    const float len = length(direction);
    if (len < 1e-5f)
    {
        return true;
    }
    const float2 d = direction / len;
    tail = a;
    head = b;
    along = (right * d.x + up * d.y) * halfSize;
    side = (right * -d.y + up * d.x) * halfSize;
    return true;
}

[outputtopology("triangle")]
[numthreads(THREAD_GROUP_SIZE, 1, 1)]
void main(
in payload Payload asID, //ASのDispatchThreadID
uint3 globalID : SV_DispatchThreadID,
uint3 localID : SV_GroupThreadID,
out vertices VertexOutput vertices[256],
out indices uint3 triangles[128]
)
{
    const uint vertexCount = 4;
    const uint primitiveCount = 2;
    const uint particlesPerGroup = THREAD_GROUP_SIZE;

    SetMeshOutputCounts(vertexCount * particlesPerGroup, primitiveCount * particlesPerGroup);

    const uint threadID = asID.threadID * (MS_GROUPS_PER_AS_THREAD * particlesPerGroup) + globalID.x;
    const uint vertexOffset = localID.x * vertexCount;
    const uint triangleOffset = localID.x * primitiveCount;

    triangles[triangleOffset + 0] = uint3(vertexOffset + 0, vertexOffset + 1, vertexOffset + 2);
    triangles[triangleOffset + 1] = uint3(vertexOffset + 1, vertexOffset + 3, vertexOffset + 2);

    float3 head, tail, along, side;
    const bool visible = EvaluateParticle(threadID, head, tail, along, side);

    for (uint i = 0; i < vertexCount; ++i)
    {
        // 0: 左上, 1: 右上, 2: 左下, 3: 右下 (右 = 引き伸ばす向き)
        const float2 uv = float2(i & 1, i >> 1);
        const float3 world = (uv.x > 0.5f ? head + along : tail - along) + side * (1.0f - uv.y * 2.0f);

        vertices[vertexOffset + i].position = visible ? mul(float4(world, 1.0f), vpMatrix) : float4(3.0f, 3.0f, 0.0f, 1.0f);
        vertices[vertexOffset + i].uv = uv;
        vertices[vertexOffset + i].instanceID = threadID;
    }
}
