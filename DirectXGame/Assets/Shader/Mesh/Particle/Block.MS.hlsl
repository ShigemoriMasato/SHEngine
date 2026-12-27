// 回転できる立方体の粒。面ごとに法線を渡し、面の向きで明るさを変えられるようにする
// AS と t0~t3, b0, b1 は Cube.MS.hlsl と同じ。t4 に粒の rotations (回転軸 x 角度[ラジアン]) を追加する
// 立方体は同時に3面までしか見えないので、カメラ側の3面だけを出す
static const uint CUBES_PER_GROUP = 16;
static const uint MS_GROUPS_PER_AS_THREAD = 64;
static const uint VERTICES_PER_CUBE = 7;
static const uint TRIANGLES_PER_CUBE = 6;

struct VertexOutput
{
    float4 position : SV_POSITION;
    uint instanceID : INSTANCE0;
    // 三角形の最初の頂点の値が、そのまま面の値になる
    nointerpolation float3 normal : NORMAL0;
};

StructuredBuffer<float3> positions : register(t0);
StructuredBuffer<float> scales : register(t1);
StructuredBuffer<uint> parentIndices : register(t2);
StructuredBuffer<float4x4> parentMatrices : register(t3);
StructuredBuffer<float3> rotations : register(t4);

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

// 透視投影の vpMatrix から、カメラの位置を求める (クリップ座標の x, y, w がすべて 0 になる点)
float3 GetEye()
{
    const float3 cx = float3(vpMatrix[0].x, vpMatrix[1].x, vpMatrix[2].x);
    const float3 cy = float3(vpMatrix[0].y, vpMatrix[1].y, vpMatrix[2].y);
    const float3 cw = float3(vpMatrix[0].w, vpMatrix[1].w, vpMatrix[2].w);
    const float3 t = float3(vpMatrix[3].x, vpMatrix[3].y, vpMatrix[3].w);
    return -(t.x * cross(cy, cw) + t.y * cross(cw, cx) + t.z * cross(cx, cy)) / dot(cx, cross(cy, cw));
}

float3 RotateVector(float3 v, float3 rotation)
{
    const float angle = length(rotation);
    if (angle < 1e-5f)
    {
        return v;
    }
    const float3 axis = rotation / angle;
    float s, c;
    sincos(angle, s, c);
    return v * c + cross(axis, v) * s + axis * dot(axis, v) * (1.0f - c);
}

[outputtopology("triangle")]
[numthreads(CUBES_PER_GROUP, 1, 1)]
void main(
    in payload Payload asID,
    uint3 globalID : SV_DispatchThreadID,
    uint3 localID : SV_GroupThreadID,
    out vertices VertexOutput vertices[CUBES_PER_GROUP * VERTICES_PER_CUBE],
    out indices uint3 triangles[CUBES_PER_GROUP * TRIANGLES_PER_CUBE])
{
    SetMeshOutputCounts(CUBES_PER_GROUP * VERTICES_PER_CUBE, CUBES_PER_GROUP * TRIANGLES_PER_CUBE);

    const uint id = asID.threadID * (MS_GROUPS_PER_AS_THREAD * CUBES_PER_GROUP) + globalID.x;
    const uint v = localID.x * VERTICES_PER_CUBE;
    const uint t = localID.x * TRIANGLES_PER_CUBE;

    if (id >= uint(maxNum) || scales[id] < 1e-4f)
    {
        [unroll]
        for (uint i = 0; i < VERTICES_PER_CUBE; ++i)
        {
            vertices[v + i].position = float4(3.0f, 3.0f, 0.0f, 1.0f);
            vertices[v + i].instanceID = 0;
            vertices[v + i].normal = float3(0.0f, 0.0f, 0.0f);
        }
        [unroll]
        for (uint j = 0; j < TRIANGLES_PER_CUBE; ++j)
        {
            triangles[t + j] = uint3(v, v, v);
        }
        return;
    }

    float3 center = positions[id];
    if (parentIndices[id] != 0xffffffff)
    {
        center = mul(float4(center, 1.0f), parentMatrices[parentIndices[id]]).xyz;
    }

    const float3 rotation = rotations[id];
    float3 x = RotateVector(float3(1.0f, 0.0f, 0.0f), rotation);
    float3 y = RotateVector(float3(0.0f, 1.0f, 0.0f), rotation);
    float3 z = RotateVector(float3(0.0f, 0.0f, 1.0f), rotation);

    // それぞれの軸を、カメラに近い面の向きにそろえる
    const float3 toEye = GetEye() - center;
    const float3 s = float3(dot(x, toEye) < 0.0f ? -1.0f : 1.0f, dot(y, toEye) < 0.0f ? -1.0f : 1.0f, dot(z, toEye) < 0.0f ? -1.0f : 1.0f);
    x *= s.x;
    y *= s.y;
    z *= s.z;

    // 0: カメラに一番近い角  1~3: そこから x/y/z へ1辺進んだ角  4~6: 2辺進んだ角
    const float size = scales[id];
    const float3 corner = center + (x + y + z) * size * 0.5f;
    const float3 points[VERTICES_PER_CUBE] =
    {
        corner,
        corner - x * size,
        corner - y * size,
        corner - z * size,
        corner - (x + y) * size,
        corner - (y + z) * size,
        corner - (z + x) * size
    };
    // 1 は z の面、2 は x の面、3 は y の面の、最初の頂点になる
    const float3 normals[VERTICES_PER_CUBE] = { z, z, x, y, z, x, y };

    [unroll]
    for (uint i = 0; i < VERTICES_PER_CUBE; ++i)
    {
        vertices[v + i].position = mul(float4(points[i], 1.0f), vpMatrix);
        vertices[v + i].instanceID = id;
        vertices[v + i].normal = normals[i];
    }

    // 軸を奇数回裏返すと表裏が逆になるので、並びを入れ替える
    const bool isMirrored = s.x * s.y * s.z > 0.0f;
    const uint3 faces[TRIANGLES_PER_CUBE] =
    {
        uint3(1, 0, 2), uint3(1, 2, 4),
        uint3(2, 0, 3), uint3(2, 3, 5),
        uint3(3, 0, 1), uint3(3, 1, 6)
    };
    [unroll]
    for (uint j = 0; j < TRIANGLES_PER_CUBE; ++j)
    {
        triangles[t + j] = v + (isMirrored ? faces[j].xzy : faces[j]);
    }
}
