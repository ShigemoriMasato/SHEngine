// プレイヤーからインタラクトエリアの中心へ伸びる誘導線 (InteractAreaRenderer)
// 芯の 1 本と、それを囲む 2 本のらせん。らせんはエリアへ近づくほど細くなり、吸い込まれるように見せる
// 粒は線に沿って動かさず、らせんの角度だけを回す

cbuffer ParticleCount : register(b0)
{
    uint particleCount;
};

// InteractAreaRenderer::GuideGPUConfig と同じ並び
cbuffer GuideConfig : register(b1)
{
    float3 start;   // プレイヤーの位置 (ワールド)
    float alpha;    // 線全体の濃さ

    float3 end;     // エリアの中心 (ワールド)
    float phase;    // らせんの回転角

    float4 color;

    float spacing;  // 点の間隔
    float3 padding;
};

StructuredBuffer<uint> indexList : register(t0);

RWStructuredBuffer<float3> positions : register(u0);
RWStructuredBuffer<float> scales : register(u2);
RWStructuredBuffer<float16_t4> colors : register(u3);

static const float kPi = 3.14159265359f;
static const uint kDotsPerPoint = 3;        // 1 点の粒 (0: 芯 / 1, 2: らせん)

static const float kStartOffset = 0.7f;     // プレイヤーに埋もれないよう、少し離れた所から始める
static const float kCoreSize = 0.1f;        // 芯の粒の大きさ
static const float kHelixSize = 0.055f;     // らせんの粒の大きさ
static const float kHelixRadius = 0.5f;     // らせんの最大の半径
static const float kHelixPitch = 2.1f;      // らせんの巻きの細かさ [rad / 長さ 1]

// 線の向きに垂直な 2 方向を作る
void MakeBasis(float3 direction, out float3 side, out float3 up)
{
    // 線がほぼ真上・真下を向くときは、別の軸を基準にする
    float3 reference = abs(direction.y) < 0.99f ? float3(0.0f, 1.0f, 0.0f) : float3(1.0f, 0.0f, 0.0f);
    side = normalize(cross(reference, direction));
    up = cross(direction, side);
}

[numthreads(128, 1, 1)]
void main(uint3 DTid : SV_DispatchThreadID)
{
    uint index = DTid.x;
    if (index >= particleCount)
    {
        return;
    }

    uint localIndex = indexList[index];
    if (localIndex == 0xffffffff)
    {
        // パーティクルが足りず、確保できなかった
        return;
    }

    // ---- 線の上の位置 ----
    uint dotIndex = index % kDotsPerPoint;
    float d = kStartOffset + (index / kDotsPerPoint) * spacing;
    float lineLength = length(end - start);

    if (d > lineLength || alpha < 0.01f)
    {
        scales[localIndex] = 0.0f;
        return;
    }

    float3 direction = (end - start) / lineLength;
    float3 position = start + direction * d;
    float size = kCoreSize;

    // ---- らせん ----
    if (dotIndex != 0)
    {
        float3 side, up;
        MakeBasis(direction, side, up);

        float open = saturate((d - kStartOffset) / 1.1f);   // プレイヤーの近くで広がり始める
        float narrow = 1.0f - 0.85f * d / lineLength;       // エリアへ近づくほど細くなる
        float angle = d * kHelixPitch - phase + (dotIndex - 1) * kPi;
        position += (side * cos(angle) + up * sin(angle)) * (kHelixRadius * open * narrow);
        size = kHelixSize;
    }

    positions[localIndex] = position;
    scales[localIndex] = size;
    colors[localIndex] = float16_t4(color.rgb, color.a * alpha);
}
