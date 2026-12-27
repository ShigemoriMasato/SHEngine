// 「突っ切る」(AppSource/MiniGame/RubbleDash) の粒に共通する部分
// 遊びの計算(どのマスが壊れたか、どれだけ溜めたか)は CPU が行い、ここではそれに従って粒を動かす
//
// バッファの添字:
//   パーティクル共通 (positions/stretches/scales/colors) : indexList[index]
//   エミッターごと (states/velocities) : index
//
// colors の a は不透明度ではなく、光る強さ (Bloom)。0 なら描かれない (RubbleParticle.PS.hlsl)
// stretches は粒を引き伸ばす向きと長さ (Stretch.MS.hlsl)。ブロックの粒では回転 (Block.hlsli)

#ifndef RUBBLE_DASH_COMMON_HLSLI
#define RUBBLE_DASH_COMMON_HLSLI

cbuffer ParticleCount : register(b0)
{
    uint particleCount;
};

// RubbleParticles::FrameData と同じ並び
cbuffer Frame : register(b1)
{
    float3 playerPosition;
    float deltaTime;

    float3 cameraPosition;
    float time;

    float flow;             // このフレームに世界が手前へ流れた距離
    float travel;           // 流れた距離の合計
    float speedFeel;        // 速さの演出の強さ (0~1)
    float power;            // 溜めた量 (0~1)

    uint isReset;           // やり直した
    uint isShot;            // 撃った
    uint isImpact;          // 弾が壁に当たった
    uint isCrash;           // 壁にぶつかった

    uint isDeflected;       // 赤い壁に弾かれた
    uint isClear;           // 赤い壁を貫いた後
    float looseVisible;     // 漂う瓦礫の大きさ (0~1)
    float looseLength;

    float3 rippleCenter;    // 赤い壁を揺らす波の中心
    float rippleTime;       // 波が立ってからの秒数
};

StructuredBuffer<uint> indexList : register(t0);

RWStructuredBuffer<float3> positions : register(u0);
RWStructuredBuffer<float3> stretches : register(u1);
RWStructuredBuffer<float> scales : register(u2);
RWStructuredBuffer<float16_t4> colors : register(u3);

RWStructuredBuffer<float4> states : register(u4);
RWStructuredBuffer<float3> velocities : register(u5);

static const float kTwoPi = 6.28318530718f;
static const float3 kGold = float3(1.0f, 0.55f, 0.16f);     // 取る物
static const float3 kWhite = float3(0.88f, 0.96f, 1.0f);    // 自分の物

// Walls.h の Cell と同じ値
static const uint kCellEmpty = 0;
static const uint kCellSolid = 1;
static const uint kCellAbsorbed = 2;
static const uint kCellScattered = 3;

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
    state = Hash(state + 0x9E3779B9u);
    return (state >> 8) * (1.0f / 16777216.0f);
}

float RandRange(inout uint state, float a, float b)
{
    return lerp(a, b, Rand01(state));
}

float3 RandDir(inout uint state)
{
    float z = Rand01(state) * 2.0f - 1.0f;
    float a = Rand01(state) * kTwoPi;
    float r = sqrt(saturate(1.0f - z * z));
    return float3(r * cos(a), r * sin(a), z);
}

// 動きごとに変わる乱数の種
uint SeedNow(uint index)
{
    return Hash(index * 0x9E3779B9u ^ asuint(time));
}

float Approach(float sharpness, float dt)
{
    return 1.0f - exp(-sharpness * dt);
}

// カメラの目の前の粒は、画面を塞ぐので小さくする
float NearFade(float3 position, float nearest, float width)
{
    return saturate((distance(position, cameraPosition) - nearest) / width);
}

void Hide(uint id)
{
    scales[id] = 0.0f;
    stretches[id] = float3(0.0f, 0.0f, 0.0f);
}

void Write(uint id, float3 position, float scale, float3 color, float glow, float3 stretch)
{
    positions[id] = position;
    scales[id] = scale;
    colors[id] = float16_t4(float4(saturate(color), clamp(glow, 0.02f, 1.0f)));
    stretches[id] = stretch;
}

// 渦を巻きながら、だんだん速くプレイヤーへ集まる
// seconds: 集まり始めてからの秒数
// 戻り値: プレイヤーに届いたら true
bool RushToPlayer(inout float3 position, float seconds, float spin, out float3 stretch)
{
    const float3 to = playerPosition - position;
    const float len = length(to);
    const float rush = (50.0f + 420.0f * seconds) * deltaTime;
    stretch = float3(0.0f, 0.0f, 0.0f);
    if (len < rush + 1.6f)
    {
        return true;
    }
    float3 dir = to / len;
    // 遠いほど大きく回り込む。近づくとまっすぐになるので、必ず届く
    dir = normalize(dir + cross(float3(0.0f, 0.0f, 1.0f), dir) * spin * saturate((len - 3.0f) / 14.0f));
    position += dir * rush;
    stretch = dir * min(rush * 1.4f, 3.0f);
    return false;
}

#endif
