// ボーンで変形するモデル。出力は ActorModel.VS.hlsl と同じ並びに、ワールド座標を足したもの
struct VSInput
{
    float3 position : POSITION0;
    float2 texCoord : TEXCOORD0;
    float3 normal : NORMAL0;
};

struct VSOutput
{
    float4 position : SV_POSITION;
    float2 texCoord : TEXCOORD0;
    float3 normal : NORMAL0;
    float3 localPosition : TEXCOORD1;
    float4 color : COLOR0;
    float4 param : TEXCOORD2;
    float3 worldPosition : TEXCOORD3;
};

// ModelData.h の VertexInfluence と同じ並び
struct VertexInfluence
{
    uint4 joint;
    float4 weight;
};

// 前半はボーンごと、後半はメッシュごとの行列 (SkeletonAnimator::GetPalette)
StructuredBuffer<float4x4> palette : register(t0);
StructuredBuffer<VertexInfluence> influences : register(t1);

cbuffer Camera : register(b0)
{
    float4x4 vp;
}

cbuffer World : register(b1)
{
    float4x4 world;
}

cbuffer MeshConfig : register(b2)
{
    uint meshMatrixIndex;
}

VSOutput main(VSInput input, uint vertexID : SV_VertexID)
{
    VertexInfluence influence = influences[vertexID];
    float total = dot(influence.weight, 1.0f);

    float4x4 skin;
    if (total > 1e-4f)
    {
        // 影響が4本を超えて切り捨てられていても縮まないよう、合計で割る
        float4 weight = influence.weight / total;
        skin = palette[influence.joint.x] * weight.x
            + palette[influence.joint.y] * weight.y
            + palette[influence.joint.z] * weight.z
            + palette[influence.joint.w] * weight.w;
    }
    else
    {
        skin = palette[meshMatrixIndex];
    }

    float4 worldPosition = mul(mul(float4(input.position, 1.0f), skin), world);

    VSOutput output;
    output.position = mul(worldPosition, vp);
    output.texCoord = input.texCoord;
    // 一様スケールのみを想定しているため、法線は回転部分で変換する (正規化は PS)
    output.normal = mul(mul(input.normal, (float3x3) skin), (float3x3) world);
    output.localPosition = input.position;
    output.color = float4(1.0f, 1.0f, 1.0f, 1.0f);
    output.param = float4(0.0f, 0.0f, 0.0f, 0.0f);
    output.worldPosition = worldPosition.xyz;
    return output;
}
