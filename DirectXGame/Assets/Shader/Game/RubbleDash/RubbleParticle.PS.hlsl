// 「突っ切る」の粒。不透明で描き、色の a を光る強さとして Bloom Mask にだけ使う
// (壁まで強く光ると白く飛んで、狙いの光や瓦礫が見えなくなるため)
struct PSInput
{
    float4 position : SV_POSITION;
    float2 uv : UV0;
    uint instanceID : INSTANCE0;
};

struct PSOutput
{
    float4 color : SV_TARGET;
    float4 bloomMask : SV_TARGET1;
};

StructuredBuffer<float16_t4> colors : register(t0);

PSOutput main(PSInput input)
{
    const float4 color = float4(colors[input.instanceID]);
    if (color.a < 0.01f)
    {
        discard;
    }
    PSOutput output;
    output.color = float4(color.rgb, 1.0f);
    output.bloomMask = float4(color.rgb * color.a, 1.0f);
    return output;
}
