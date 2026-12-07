// StartPoint の毎フレームの更新
//   Wall  : 固定された粒は元の位置へ戻り、ほぐれた粒は漂う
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

// 道の奥行き (ローカル Z)。BezierPath/StartPoint の終点に合わせる
static const float kRoadLength = 262.0f;

// a から b へ、dt 秒分だけ指数で近づける割合
float Approach(float sharpness, float dt)
{
    return 1.0f - exp(-sharpness * dt);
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
            // 固定された粒: 衝撃で押し出された分が元に戻る
            pos = lerp(pos, WallOrigin(index), Approach(springSharpness, dt));
        }
        positions[localIndex] = pos;
        color[localIndex] = float16_t4(saturate(baseColor + flash));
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
            color[localIndex] = float16_t4(saturate(baseColor + flash));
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
