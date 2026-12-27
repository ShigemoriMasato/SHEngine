// 画面に重ねる四角。1280x720 の画面で、左上からの位置と大きさを指定する
struct VSInput
{
    float3 position : POSITION0;    // -0.5 ~ 0.5 の板
    float2 texCoord : TEXCOORD0;
    float3 normal : NORMAL0;
};

struct VSOutput
{
    float4 position : SV_POSITION;
    float4 color : COLOR0;
};

// Hud::Rect と同じ並び
struct Rect
{
    float2 min;
    float2 size;
    float4 color;
};
StructuredBuffer<Rect> rects : register(t0);

VSOutput main(VSInput input, uint instanceID : SV_InstanceID)
{
    const Rect rect = rects[instanceID];
    const float2 pixel = rect.min + float2(input.position.x + 0.5f, 0.5f - input.position.y) * rect.size;

    VSOutput output;
    output.position = float4(pixel.x / 1280.0f * 2.0f - 1.0f, 1.0f - pixel.y / 720.0f * 2.0f, 0.0f, 1.0f);
    output.color = rect.color;
    return output;
}
