// テクスチャの 1 ピクセルを 1 粒として並べ、visibility に応じて霧散 / 出現させる (Particle::Image)
//   visibility 1: 画像の形 / 0: 完全に霧散して見えない
// 速度などの状態は持たず、毎フレーム visibility だけから全てを求める。途中で値を戻してもそのまま逆再生になる

cbuffer ParticleCount : register(b0)
{
    uint particleCount;
};

// Particle::Image::GPUConfig と同じ並び
cbuffer ImageConfig : register(b1)
{
    uint2 imageSize;
    float visibility;
    float pixelSize;        // 1 ピクセルの大きさ

    float scatterDistance;  // 霧散しきるまでに流れる距離
    float flowScale;        // 流れの細かさ (大きいほど細かい渦)
    float stagger;          // 粒ごとの開始のばらつき (0 ~ 0.95)
    float alphaThreshold;   // これ未満のアルファのピクセルは粒を出さない

    float3 drift;           // 霧散しきったときに全体が流れる量
    float randomness;       // 流れに混ぜる粒ごとのランダムさ

    float4 tint;            // 画像の色に掛ける色
};

StructuredBuffer<uint> indexList : register(t0);
Texture2D<float4> image : register(t1);

RWStructuredBuffer<float3> positions : register(u0);
RWStructuredBuffer<float> scales : register(u2);
RWStructuredBuffer<float16_t4> color : register(u3);

static const uint kFlowSteps = 6;

uint Hash(uint x)
{
    x ^= x >> 16;
    x *= 0x7feb352d;
    x ^= x >> 15;
    x *= 0x846ca68b;
    x ^= x >> 16;
    return x;
}

// [0, 1)
float Rand01(inout uint state)
{
    state = Hash(state);
    return (state >> 8) * (1.0f / 16777216.0f);
}

float3 RandDir(inout uint state)
{
    float z = Rand01(state) * 2.0f - 1.0f;
    float a = Rand01(state) * 6.28318530718f;
    float r = sqrt(saturate(1.0f - z * z));
    return float3(r * cos(a), r * sin(a), z);
}

// 発散のない流れ (ABC flow を 2 段重ねたもの)。近くの粒が同じ向きへ流れるので、煙のような筋になる
float3 Flow(float3 p)
{
    float3 q = p * 2.3f + 4.1f;
    float3 large = float3(sin(p.z) + cos(p.y), sin(p.x) + cos(p.z), sin(p.y) + cos(p.x));
    float3 detail = float3(sin(q.z) + cos(q.y), sin(q.x) + cos(q.z), sin(q.y) + cos(q.x));
    return large * 0.5f + detail * 0.25f;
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

    uint2 pixel = uint2(index % imageSize.x, index / imageSize.x);
    float4 texColor = image.Load(int3(pixel, 0));

    // ---- 霧散の進み具合 (0: 画像の形 / 1: 霧散しきった) ----
    uint state = Hash(index + 0x9E3779B9u);
    float delay = Rand01(state) * stagger;
    float dispersion = 1.0f - smoothstep(0.0f, 1.0f, saturate((visibility - delay) / (1.0f - stagger)));

    if (texColor.a < alphaThreshold || dispersion >= 1.0f)
    {
        scales[localIndex] = 0.0f;
        return;
    }

    // ---- 位置 (エミッターのローカル。-Z 側から見て正しい向き) ----
    float2 plane = (float2(pixel) + 0.5f - float2(imageSize) * 0.5f) * pixelSize;
    float3 position = float3(plane.x, -plane.y, 0.0f);

    if (dispersion > 0.0f)
    {
        float3 randomDir = RandDir(state) * randomness;
        float stepLength = scatterDistance * dispersion / kFlowSteps;
        for (uint i = 0; i < kFlowSteps; ++i)
        {
            position += (Flow(position * flowScale) + randomDir) * stepLength;
        }
        position += drift * dispersion;
    }

    // ---- 大きさと色 ----
    // 並んだときに隙間が見えないよう、少しだけ重ねる
    float fade = 1.0f - smoothstep(0.4f, 1.0f, dispersion);
    positions[localIndex] = position;
    scales[localIndex] = pixelSize * 1.02f * lerp(0.3f, 1.0f, fade);
    color[localIndex] = float16_t4(texColor.rgb * tint.rgb, tint.a * fade);
}
