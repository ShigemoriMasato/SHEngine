// 霧の粒の描画 (PS): ふちに向かって薄くなる丸
struct PSInput
{
    float4 position : SV_POSITION;
    float2 uv : UV0;
    uint instanceID : INSTANCE0;
};

struct PSOutput
{
    float4 color : SV_TARGET;
    float4 blurMask : SV_TARGET1;
};

StructuredBuffer<float4> colors : register(t0);

PSOutput main(PSInput input)
{
    float2 fromCenter = input.uv * 2.0f - 1.0f;
    float r2 = dot(fromCenter, fromCenter);
    if (r2 > 1.0f)
    {
        discard;
    }
    float falloff = 1.0f - r2;

    float4 color = colors[input.instanceID];
    color.a *= falloff * falloff;
    if (color.a < 0.004f)
    {
        discard;
    }

    PSOutput output;
    output.color = color;
    output.blurMask = color;
    return output;
}
