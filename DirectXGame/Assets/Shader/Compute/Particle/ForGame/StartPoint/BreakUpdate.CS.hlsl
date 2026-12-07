// StartPoint の毎フレームの更新
//   Wall  : 固定された粒は波打つ壁の位置へ戻り、ほぐれた粒は漂う
//   Broken: 吹き飛んだ粒が減速しながら回る
//   Road  : 道の手前から奥へ順に、道の座標 (RoadPosition/RoadRotation/RoadColor) へ補完する
#include "BreakCommon.hlsli"

cbuffer WallColor : register(b2)
{
    float4 baseColor;
};

StructuredBuffer<float3> roadPosition : register(t1);
StructuredBuffer<float3> roadRotation : register(t2);
StructuredBuffer<float16_t4> roadColor : register(t3);
// 壁のムラ (512x512, 継ぎ目なし)
Texture2D<float4> noiseTexture : register(t4);

// 道の奥行き (ローカル Z)。BezierPath/StartPoint の終点に合わせる
static const float kRoadLength = 262.0f;

// a から b へ、dt 秒分だけ指数で近づける割合
float Approach(float sharpness, float dt)
{
    return 1.0f - exp(-sharpness * dt);
}

// ---- 壁の色と波 ----
static const float3 kCenterColor = float3(0.2f, 0.3f, 0.38f); // 中央の色
static const float kCenterRadius = 25.0f;   // 中央の色が広がる大きさ
static const float kWaveBright = 0.1f;      // 波による明暗の強さ
static const float kWaveY = 0.075f;         // 上下の揺れ (輪郭に出る。上げすぎると粒の間に隙間が出る)
static const float kWaveZ = 0.15f;          // 前後の揺れ
static const float kNoiseStrength = 0.35f;   // ムラの強さ

// 波の高さ (-1 ~ 1)。中央から外へ広がる波に、斜めの波を混ぜる
float Wave(float3 origin)
{
    float ring = sin(length(origin.xy) * 0.6f - time * 1.5f);
    float diagonal = sin(origin.x * 0.35f + origin.y * 0.5f + time * 0.9f);
    return ring * 0.7f + diagonal * 0.3f;
}

// ---- 叩いたときの大きな波 ----
static const float kRippleHeight = 2.5f;    // 1回目の高さ (プレイヤー側への膨らみ)
static const float kRippleGrow = 0.5f;      // 叩くごとに高くなる割合
static const float kRippleMaxHeight = 6.0f;
static const float kRippleSpeed = 80.0f;    // 広がる速さ
static const float kRippleWidth = 4.0f;     // 波の幅。高さに対して細すぎると、粒の間に隙間が出る
static const float kRippleReach = 40.0f;    // 弱まるまでの距離
static const float3 kRippleLight = float3(0.1f, 0.1f, 0.1f); // 波の頭の光 (Bloom で白飛びしやすいのでごく弱く)

// 叩いてから t 秒後の波の強さ (0 ~ 1)。叩いた場所を中心にした輪が、外へ広がる
float Ripple(float3 origin, float t)
{
    float dist = length(origin.xy - hitPosition.xy);
    float front = max(t, 0.0f) * kRippleSpeed;
    float x = (dist - front) / kRippleWidth;
    // 出始めは 0 から立ち上げる
    return exp(-x * x) * saturate(front / kRippleWidth) * exp(-dist / kRippleReach);
}

// 波の強さを Z のずれにする。プレイヤーのいる側へ膨らませる
float RippleOffset(float strength)
{
    float height = min(kRippleHeight * (1.0f + kRippleGrow * (max(hitCount, 1u) - 1u)), kRippleMaxHeight);
    return strength * height * (hitPosition.z <= 0.0f ? -1.0f : 1.0f);
}

float LoadNoise(int2 p)
{
    // sRGB として読まれるので元の明るさへ戻し、ほぼ -1 ~ 1 に広げる
    float value = pow(noiseTexture.Load(int3(p & 511, 0)).r, 1.0f / 2.2f);
    return clamp((value - 0.49f) * 6.0f, -1.0f, 1.0f);
}

// 壁のムラ (-1 ~ 1)。粒に固定で、大きいムラと 1/3 の細かいムラを重ねる
float WallNoise(uint index)
{
    int2 p = int2(index % wallSize.x, index / wallSize.x);
    // 斜めにずらして、左右で同じ模様が並ばないようにする
    p.y += p.x / 2;
    return LoadNoise(p) * 0.65f + LoadNoise(p * 3) * 0.35f;
}

// 中央は kCenterColor、外側へ向かって baseColor (ImGui の Wall Color) になる
float4 WaveColor(uint index)
{
    float3 origin = WallOrigin(index);
    float center = exp(-dot(origin.xy, origin.xy) / (kCenterRadius * kCenterRadius));
    float3 c = lerp(baseColor.rgb, kCenterColor, center);
    c *= (1.0f + Wave(origin) * kWaveBright) * (1.0f + WallNoise(index) * kNoiseStrength);
    return float4(c, baseColor.a);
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
    uint state = Hash(index * 0x9E3779B9u + 0x7F4A7C15u);
    float dt = deltaTime;
    bool isWall = index < WallParticleCount();

    float3 pos = positions[localIndex];
    float3 vel = velocity[index];
    float4 flash = float4(addColor[index]);
    // 衝撃の光はすぐ消える
    flash.rgb *= exp(-4.0f * dt);
    addColor[index] = float16_t4(flash);

    if (phase == kPhaseWall)
    {
        if (!isWall)
        {
            return;
        }
        float3 origin = WallOrigin(index);
        float ripple = Ripple(origin, rippleTime);

        if (loose[index] > 0.0f)
        {
            // ほぐれた粒: ゆらぎながら漂い、少しずつ小さくなる
            float wobble = time * (1.0f + Rand01(state)) + index * 0.1f;
            vel += float3(sin(wobble), cos(wobble * 1.3f), sin(wobble * 0.7f)) * loosenSpeed * 0.15f * dt;
            vel *= exp(-looseDrag * dt);
            pos += vel * dt;
            velocity[index] = vel;
            rotations[localIndex] += vel * dt * 2.0f;
            scales[localIndex] = max(scales[localIndex] - WallScale() * 0.05f * dt, WallScale() * 0.6f);
        }
        else
        {
            // 固定された粒: 衝撃で押し出された分が、波打つ壁の位置へ戻る。叩くほど前後の揺れが荒くなる
            float3 target = origin;
            float wave = Wave(origin);
            target.y += wave * kWaveY;
            target.z += wave * kWaveZ * (1.0f + hitCount);
            // 大きな波は、前のフレームの分を外してから今の分を足す。戻る速さに関係なく波の形がそのまま出る
            pos.z -= RippleOffset(Ripple(origin, rippleTime - dt));
            pos = lerp(pos, target, Approach(springSharpness, dt));
            pos.z += RippleOffset(ripple);
        }
        positions[localIndex] = pos;
        color[localIndex] = float16_t4(saturate(WaveColor(index) + flash + float4(kRippleLight * ripple, 0.0f)));
        return;
    }

    if (phase == kPhaseBroken)
    {
        vel *= exp(-brokenDrag * dt);
        pos += vel * dt;
        positions[localIndex] = pos;
        velocity[index] = vel;
        rotations[localIndex] += vel * dt * 3.0f;
        if (isWall)
        {
            color[localIndex] = float16_t4(saturate(WaveColor(index) + flash));
        }
        return;
    }

    // ---- Road ----
    // 道の手前の粒から順に開始し (少しだけばらつかせる)、補完の強さを 0 から上げていく
    float along = saturate(roadPosition[index].z / kRoadLength);
    float delay = (along * 0.9f + Rand01(state) * 0.1f) * roadStagger;
    float weight = saturate((phaseTime - delay) / max(roadBlendTime, 1e-4f));
    weight = weight * weight * (3.0f - 2.0f * weight);

    // 残っている勢いは消していく
    vel *= exp(-(brokenDrag + 4.0f * weight) * dt);
    pos += vel * dt;
    velocity[index] = vel;

    float t = Approach(roadSharpness * weight, dt);
    float4 targetColor = float4(roadColor[index]);
    float targetScale = targetColor.a > 0.0f ? particleScale : 0.0f;

    positions[localIndex] = lerp(pos, roadPosition[index], t);
    rotations[localIndex] = lerp(rotations[localIndex], roadRotation[index], t);
    scales[localIndex] = lerp(scales[localIndex], targetScale, t);
    color[localIndex] = float16_t4(lerp(float4(color[localIndex]), saturate(targetColor + flash * float4(1.0f, 1.0f, 1.0f, 0.0f)), t));
}
