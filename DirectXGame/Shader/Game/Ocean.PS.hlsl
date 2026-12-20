// 海の粒の描画 (PS): 不透明の丸。深度を書くので、並べ替えなくても前後が正しくなる
struct PSInput
{
    float4 position : SV_POSITION;
    float2 uv : UV0;
    nointerpolation float4 color : COLOR0;
};

struct PSOutput
{
    float4 color : SV_TARGET;
    float4 blurMask : SV_TARGET1;
};

PSOutput main(PSInput input)
{
    float2 fromCenter = input.uv * 2.0f - 1.0f;
    if (dot(fromCenter, fromCenter) > 1.0f)
    {
        discard;
    }

    PSOutput output;
    output.color = input.color;
    output.blurMask = input.color;
    return output;
}
