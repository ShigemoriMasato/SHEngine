// 「突っ切る」のブロックの粒。面の向きで明るさを変え、立体に見せる
// 色の a は不透明度ではなく、光る強さ (Bloom Mask にだけ使う)
struct PSInput
{
    float4 position : SV_POSITION;
    uint instanceID : INSTANCE0;
    nointerpolation float3 normal : NORMAL0;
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

    // 上の面を一番明るく、手前をふつう、横と下を暗くする
    const float3 light = normalize(float3(0.35f, 0.85f, -0.55f));
    const float shade = 0.38f + 0.9f * saturate(dot(input.normal, light));

    PSOutput output;
    output.color = float4(color.rgb * shade, 1.0f);
    output.bloomMask = float4(color.rgb * shade * color.a, 1.0f);
    return output;
}
