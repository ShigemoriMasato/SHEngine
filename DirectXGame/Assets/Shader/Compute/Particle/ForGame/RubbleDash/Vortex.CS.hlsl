// 溜めた瓦礫。白い粒の輪になって、プレイヤーの足元を回る
//   輪   : 後ろから見ると薄い帯になり、前を塞がない。溜めた量は、粒の数と明るさで見せる
//   弾   : 撃つと1本の槍に集まって飛ぶ
//   破片 : 壁に当たる・自分がぶつかると飛び散る
// states: x=状態 y=状態に入ってからの秒数 z=見えている割合 w=寿命
#include "Common.hlsli"

static const float kModeRing = 0.0f;
static const float kModeShot = 1.0f;
static const float kModeScatter = 2.0f;

static const float kShotSpeed = 230.0f;
static const float kShotSeconds = 2.0f;

void StartScatter(inout float4 state, out float3 velocity, float3 base, inout uint seed)
{
    velocity = base + float3(RandRange(seed, -24.0f, 24.0f), RandRange(seed, -8.0f, 26.0f), RandRange(seed, 5.0f, 58.0f));
    state = float4(kModeScatter, 0.0f, state.z, RandRange(seed, 0.35f, 0.9f));
}

[numthreads(128, 1, 1)]
void main(uint3 DTid : SV_DispatchThreadID)
{
    const uint index = DTid.x;
    if (index >= particleCount)
    {
        return;
    }
    const uint id = indexList[index];
    if (id == 0xffffffff)
    {
        return;
    }

    uint fixedSeed = Hash(index + 1u);
    const float a0 = Rand01(fixedSeed);
    const float a1 = Rand01(fixedSeed);
    const float a2 = Rand01(fixedSeed);
    const float order = Rand01(fixedSeed);

    uint seed = SeedNow(index);
    float4 state = states[index];
    float3 velocity = velocities[index];
    float3 position = positions[id];

    if (isReset != 0)
    {
        state = float4(kModeRing, 0.0f, 0.0f, 0.0f);
        position = playerPosition;
    }

    // 溜めた量の割合だけ、粒を見せる
    const float root = sqrt(power);
    const bool isActive = order < root && isClear == 0;

    if (state.x == kModeRing && state.z > 0.05f)
    {
        if (isShot != 0)
        {
            // 輪が細く集まって、槍のように飛んでいく。撃った量が多いほど太い
            const float r = (0.3f + 2.2f * state.z) * sqrt(a1);
            const float2 goal = playerPosition.xy + float2(cos(a0 * kTwoPi), sin(a0 * kTwoPi)) * r;
            velocity = float3((goal - position.xy) * 7.0f, kShotSpeed * lerp(0.82f, 1.0f, a2));
            state = float4(kModeShot, 0.0f, state.z, kShotSeconds);
        }
        else if (isCrash != 0 && !isActive)
        {
            StartScatter(state, velocity, float3(0.0f, 0.0f, 0.0f), seed);
        }
    }
    if (state.x == kModeShot && isImpact != 0)
    {
        StartScatter(state, velocity, isDeflected != 0 ? float3(0.0f, 6.0f, -75.0f) : float3(0.0f, 0.0f, 0.0f), seed);
    }

    state.y += deltaTime;

    if (state.x == kModeRing)
    {
        const float appear = state.z;
        state.z = saturate(state.z + (isActive ? 5.0f : -5.0f) * deltaTime);
        if (appear <= 0.0f)
        {
            // 新しく増えた粒は、外側から巻き込まれるように現れる
            position = playerPosition + RandDir(seed) * 4.0f;
        }
        const float r = (1.9f + 1.9f * root) * (0.72f + 0.5f * a1);
        const float a = a0 * kTwoPi + time * (9.0f - 3.0f * a1);
        const float thick = (a2 - 0.5f) * (0.25f + 0.35f * a1);
        const float3 goal = float3(playerPosition.x + cos(a) * r, max(playerPosition.y - 0.7f + thick, 0.15f), playerPosition.z + sin(a) * r);
        position = lerp(position, goal, Approach(13.0f, deltaTime));
        const float3 tangent = float3(-sin(a), 0.0f, cos(a)) * r * 0.09f;
        Write(id, position, lerp(0.04f, 0.085f, a2) * state.z, kWhite * (0.7f + 0.3f * a1), 0.2f + 0.6f * root, tangent);
    }
    else if (state.x == kModeShot)
    {
        position += velocity * deltaTime;
        // 横へ集まる動きは、すぐに止める
        velocity.xy *= exp(-7.0f * deltaTime);
        Write(id, position, lerp(0.1f, 0.24f, a2), kWhite, 0.9f, velocity * 0.022f);
        if (state.y > state.w)
        {
            state = float4(kModeRing, 0.0f, 0.0f, 0.0f);
        }
    }
    else
    {
        velocity.y -= 24.0f * deltaTime;
        position += velocity * deltaTime;
        position.z -= flow;
        const float fade = 1.0f - smoothstep(state.w * 0.5f, state.w, state.y);
        Write(id, position, lerp(0.08f, 0.2f, a2) * fade * NearFade(position, 2.0f, 4.0f), kWhite, 0.8f * fade, velocity * 0.03f);
        if (state.y > state.w)
        {
            state = float4(kModeRing, 0.0f, 0.0f, 0.0f);
        }
    }

    states[index] = state;
    velocities[index] = velocity;
}
