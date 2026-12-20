// クジラの描画 (PS): 潜っていくときに、深い所ほど透明にする
struct PSInput
{
    float4 position : SV_POSITION;
    float2 texCoord : TEXCOORD0;
    float3 normal : NORMAL0;
    float3 localPosition : TEXCOORD1;
    float4 color : COLOR0;
    float4 param : TEXCOORD2;
    float3 worldPosition : TEXCOORD3;
};

struct PSOutput
{
    float4 color : SV_TARGET0;
    float4 bloomMask : SV_TARGET1;
};

cbuffer Material : register(b0)
{
    float4 baseColor;
    int textureIndex;
    int3 materialPadding;
}

// Whale.h の DrawConfig と同じ並び
cbuffer WhaleConfig : register(b1)
{
    float waterLevel;
    float fadeDepth; // この深さから透明になり始める
    float fadeRange; // さらにこれだけ深いと、完全に透明になる
    float depthFade; // 深さで透明にする強さ (0: しない, 1: する)

    float opacity; // 全体の不透明度
    float brightness;
    float2 padding;
}

Texture2D<float4> textures[] : register(t8);
SamplerState gSampler : register(s0);

PSOutput main(PSInput input)
{
    float depth = waterLevel - input.worldPosition.y;
    float alpha = opacity * (1.0f - depthFade * saturate((depth - fadeDepth) / max(fadeRange, 0.01f)));
    if (alpha < 0.01f)
    {
        discard;
    }

    float3 albedo = baseColor.rgb;
    if (textureIndex >= 0)
    {
        // テクスチャのアルファは使わない (仮のモデルでは、粒の密度が入っている)
        albedo *= textures[textureIndex].Sample(gSampler, input.texCoord).rgb;
    }

    // 簡易な平行光源 (ActorModel.PS.hlsl と同じ)
    float3 lightDirection = normalize(float3(0.3f, -1.0f, 0.4f));
    float diffuse = saturate(dot(normalize(input.normal), -lightDirection)) * 0.6f + 0.4f;

    PSOutput output;
    output.color = float4(albedo * diffuse * brightness, alpha);
    output.bloomMask = output.color;
    return output;
}
