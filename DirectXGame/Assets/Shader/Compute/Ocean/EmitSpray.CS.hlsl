// 海 ④ 飛沫を出す。物体の表面の点をランダムに選び、条件に合えばそこから出す
//   - しぶき: 物体が水面を横切っている所。外と上へ弾ける
//   - 滴り  : 水から出た体の表面。体と同じ速度で離れ、重力で流れ落ちる
#include "OceanCommon.hlsli"

StructuredBuffer<float3> state : register(t0);
RWStructuredBuffer<float4> positions : register(u0); // xyz: 位置, w: 大きさ
RWStructuredBuffer<float4> velocities : register(u1); // xyz: 速度, w: 残りの寿命 [秒]

static const uint kMaxTries = 24;

// カプセルの表面の点を選ぶ。along は軸の上の位置 (0～1)
void SampleCapsule(OceanBody body, inout uint random, out float3 position, out float3 normal, out float along)
{
    float3 axis = body.end - body.start;
    float axisLength = length(axis);
    float3 direction = axisLength > 1e-4f ? axis / axisLength : float3(0.0f, 0.0f, 1.0f);

    float x = Random01(random) * (axisLength + 2.0f * body.radius) - body.radius;
    normal = RandomDirection(random);
    if (x >= 0.0f && x <= axisLength)
    {
        // 胴: 軸に垂直な向きだけにする
        float3 side = normal - direction * dot(normal, direction);
        float sideLength = length(side);
        normal = sideLength > 1e-3f ? side / sideLength : normal;
    }
    else
    {
        // 両端の半球
        float outward = x < 0.0f ? -1.0f : 1.0f;
        normal = dot(normal, direction) * outward < 0.0f ? -normal : normal;
    }
    x = clamp(x, 0.0f, axisLength);
    along = axisLength > 1e-4f ? x / axisLength : 0.0f;
    position = body.start + direction * x + normal * body.radius;
}

[numthreads(OCEAN_THREADS, 1, 1)]
void main(uint3 DTid : SV_DispatchThreadID)
{
    uint index = DTid.x;
    if (index >= emitCount)
    {
        return;
    }
    uint slot = (emitOffset + index) % sprayCount;
    uint random = Pcg(index ^ Pcg(seed));

    // ---- どの物体の、どちらの飛沫か ----
    uint rest = index;
    uint bodyIndex = 0;
    bool isDrip = false;
    for (; bodyIndex < bodyCount; ++bodyIndex)
    {
        if (rest < bodies[bodyIndex].splashCount)
        {
            break;
        }
        rest -= bodies[bodyIndex].splashCount;
        if (rest < bodies[bodyIndex].dripCount)
        {
            isDrip = true;
            break;
        }
        rest -= bodies[bodyIndex].dripCount;
    }

    float4 newPosition = float4(0.0f, 0.0f, 0.0f, 0.0f);
    float4 newVelocity = float4(0.0f, 0.0f, 0.0f, 0.0f);

    if (bodyIndex < bodyCount)
    {
        OceanBody body = bodies[bodyIndex];
        const float band = 0.3f + 0.35f * body.radius;

        for (uint i = 0; i < kMaxTries; ++i)
        {
            float3 position;
            float3 normal;
            float along;
            SampleCapsule(body, random, position, normal, along);
            if (AreaFade(position.xz) < 0.2f)
            {
                continue;
            }
            float surfaceY = waterLevel + Swell(position.xz) + SampleState(state, position.xz).x;
            float height = position.y - surfaceY;
            if (isDrip ? height < 0.2f : abs(height) > band)
            {
                continue;
            }

            float3 bodyVelocity = lerp(body.startVelocity, body.endVelocity, along);
            float speed = length(bodyVelocity);
            float3 velocity;
            if (isDrip)
            {
                velocity = bodyVelocity * 0.9f + RandomDirection(random) * 0.6f;
            }
            else
            {
                float3 outward = float3(normal.x, 0.0f, normal.z);
                // 飛び出すときは水ごと持ち上げる。飛び込むときは下向きの勢いを渡さない (上へ弾けるため)
                float3 carried = bodyVelocity * splashCarry;
                carried.y = max(carried.y, 0.0f);
                // 高く上がる粒は少しだけにして、根元が濃く先がまばらな形にする
                float lift = Random01(random);
                velocity = carried
                    + outward * (speed * splashOut * (0.3f + 0.7f * Random01(random)))
                    + float3(0.0f, speed * splashUp * lift * lift, 0.0f)
                    + RandomDirection(random) * (speed * splashRandom * Random01(random));
                position.y = max(position.y, surfaceY + 0.05f);
            }

            position += normal * 0.05f;
            // 1フレームに出す粒が同じ場所に固まって、縞に見えるのを防ぐ
            position += velocity * (deltaTime * Random01(random));

            newPosition = float4(position, spraySize);
            newVelocity = float4(velocity, sprayLife * (0.4f + 0.6f * Random01(random)));
            break;
        }
    }

    positions[slot] = newPosition;
    velocities[slot] = newVelocity;
}
