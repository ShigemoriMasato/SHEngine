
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

StructuredBuffer<float16_t4> colors : register(t0);

Texture2D gTexture : register(t1);
SamplerState sampler : register(s0);

PSOutput main(PSInput input)
{
    PSOutput output;
    float4 texColor = gTexture.Sample(sampler, input.uv);
    output.color = texColor * colors[input.instanceID];
    if (output.color.a < 0.01f) {
        discard;
    }
    output.blurMask = output.color;
    return output;
}
