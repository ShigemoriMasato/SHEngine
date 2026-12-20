// 粒ごとの法線を向く板。法線の側からだけ見えて、裏からは見えない (裏面カリング)
// モデルの表面に置いた粒 (SurfaceModel.CS.hlsl) を描くと、奥側の面の粒が消えて、手前の面だけが残る
// AS と t0~t3, b0, b1 は Quad.MS.hlsl と同じ。t4 に粒の rotations (法線が入っている) を追加する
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
StructuredBuffer<float3> normals : register(t4); // エミッターのローカル空間

cbuffer MaxNum : register(b0)
{
    int maxNum;
};
cbuffer Camera : register(b1)
{
    float4x4 vpMatrix;
    float4x4 billboardMatrix; // 使わない (Quad.MS.hlsl と同じ並びにするため残す)
};

#ifdef PARTICLE_WAVE
#include "Wave.hlsli"
#endif

struct Payload
{
    uint threadID;
};

// 粒を計算する。描かないものは false
bool EvaluateParticle(uint threadID, out float3 center, out float3 right, out float3 up)
{
    center = float3(0.0f, 0.0f, 0.0f);
    right = float3(0.0f, 0.0f, 0.0f);
    up = float3(0.0f, 0.0f, 0.0f);

    if (threadID >= uint(maxNum) || scales[threadID] < 1e-6f)
    {
        return false;
    }

    float4x4 parentMatrix = float4x4(1, 0, 0, 0,
                                    0, 1, 0, 0,
                                    0, 0, 1, 0,
                                    0, 0, 0, 1);
    if (parentIndices[threadID] != 0xffffffff)
    {
        parentMatrix = parentMatrices[parentIndices[threadID]];
    }

    // 法線は親行列の逆転置で変換する (余因子行列を使う。左右反転の行列でも外向きのまま)
    const float3 row0 = parentMatrix[0].xyz;
    const float3 row1 = parentMatrix[1].xyz;
    const float3 row2 = parentMatrix[2].xyz;
    const float det = dot(row0, cross(row1, row2));
    const float3 localNormal = normals[threadID];
    float3 normal = localNormal.x * cross(row1, row2) + localNormal.y * cross(row2, row0) + localNormal.z * cross(row0, row1);
    normal *= det < 0.0f ? -1.0f : 1.0f;
    const float normalLength = length(normal);
    // 親行列のスケールが 0 のもの (隠している) もここで弾く
    if (normalLength < 1e-12f)
    {
        return false;
    }
    normal /= normalLength;

    center = mul(float4(positions[threadID], 1.0f), parentMatrix).xyz;
    float size = scales[threadID] * pow(abs(det), 1.0f / 3.0f);

#ifdef PARTICLE_WAVE
    float3 waveOffset;
    float waveReveal;
    EvaluateParticleWave(center, waveOffset, waveReveal);
    center += waveOffset;
    size *= waveReveal;
#endif

    if (size < 1e-6f)
    {
        return false;
    }

    // 板は -Z 側から見えるので、Z 軸を法線の逆に向ける
    const float3 axisZ = -normal;
    const float3 reference = abs(axisZ.y) < 0.99f ? float3(0.0f, 1.0f, 0.0f) : float3(1.0f, 0.0f, 0.0f);
    right = normalize(cross(reference, axisZ));
    up = cross(axisZ, right);
    right *= size;
    up *= size;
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

    float3 center, right, up;
    const bool visible = EvaluateParticle(threadID, center, right, up);

    for (uint i = 0; i < vertexCount; ++i)
    {
        // 0: 左上, 1: 右上, 2: 左下, 3: 右下
        const float2 uv = float2(i & 1, i >> 1);
        const float3 world = center + right * (uv.x - 0.5f) + up * (0.5f - uv.y);

        vertices[vertexOffset + i].position = visible ? mul(float4(world, 1.0f), vpMatrix) : float4(3.0f, 3.0f, 0.0f, 1.0f);
        vertices[vertexOffset + i].uv = uv;
        vertices[vertexOffset + i].instanceID = threadID;
    }
}
