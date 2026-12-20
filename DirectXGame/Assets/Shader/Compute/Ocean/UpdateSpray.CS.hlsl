// 海 ⑤ 飛沫を動かす
//   - 重力と空気抵抗、渦で筋に分かれながら落ちる
//   - 物体にぶつかると、表面に沿って流れ、動きに引きずられる
//   - 水面に落ちると水面を叩いて消える (一部は小さく跳ねる)
#include "OceanCommon.hlsli"

StructuredBuffer<float3> state : register(t0);
RWStructuredBuffer<float4> positions : register(u0); // xyz: 位置, w: 大きさ
RWStructuredBuffer<float4> velocities : register(u1); // xyz: 速度, w: 残りの寿命 [秒]
RWStructuredBuffer<float4> colors : register(u2);
RWStructuredBuffer<int> impulses : register(u3);

[numthreads(OCEAN_THREADS, 1, 1)]
void main(uint3 DTid : SV_DispatchThreadID)
{
    uint index = DTid.x;
    if (index >= sprayCount)
    {
        return;
    }

    float4 packedVelocity = velocities[index];
    float life = packedVelocity.w - deltaTime;
    if (life <= 0.0f)
    {
        positions[index].w = 0.0f;
        velocities[index].w = 0.0f;
        return;
    }

    uint random = Pcg(index ^ 0x9E3779B9u);
    float sizeRandom = Random01(random);
    float brightRandom = Random01(random);

    float3 position = positions[index].xyz;
    float3 velocity = packedVelocity.xyz;

    velocity.y -= gravity * deltaTime;
    velocity += Turbulence(position) * sprayTurbulence * deltaTime;
    // 小さい粒ほど空気に止められやすい
    velocity *= exp(-sprayDrag * (1.5f - sizeRandom) * deltaTime);
    position += velocity * deltaTime;

    // ---- 物体 ----
    for (uint i = 0; i < bodyCount; ++i)
    {
        BodyContact contact = ContactBody(bodies[i], position);
        if (contact.gap >= 0.0f)
        {
            continue;
        }
        position -= contact.normal * contact.gap;
        // 物体から見た速度で、めり込む向きを消し、表面に沿う向きは摩擦で弱める
        float3 relative = velocity - contact.velocity;
        relative -= contact.normal * min(dot(relative, contact.normal), 0.0f);
        relative *= exp(-sprayFriction * deltaTime);
        velocity = contact.velocity + relative;
    }

    // ---- 水面 ----
    if (AreaFade(position.xz) > 0.0f)
    {
        float3 s = SampleState(state, position.xz);
        float surfaceY = waterLevel + Swell(position.xz) + s.x;
        if (position.y < surfaceY && velocity.y < s.y)
        {
            int2 cell = int2(round(WorldToGrid(position.xz)));
            InterlockedAdd(impulses[CellIndex(cell)], int((velocity.y - s.y) * IMPULSE_SCALE));

            uint bounceRandom = Pcg(index ^ Pcg(seed));
            if (velocity.y < -3.0f && Random01(bounceRandom) < 0.3f)
            {
                position.y = surfaceY;
                velocity = float3(velocity.x * 0.5f, velocity.y * -0.25f, velocity.z * 0.5f);
                life = min(life, 0.8f);
            }
            else
            {
                life = 0.0f;
            }
        }
    }

    // 消えるときは小さくする (深度を書くので、薄くすると後ろの粒に穴が空く)
    float size = spraySize * (0.4f + 1.2f * sizeRandom * sizeRandom) * saturate(life / 0.5f);
    positions[index] = float4(position, size);
    velocities[index] = float4(velocity, life);

    // 速い水ほど白い
    float white = saturate(length(velocity) / 12.0f);
    colors[index] = float4(lerp(crestColor, foamColor, 0.35f + 0.65f * white) * (0.6f + 0.5f * brightRandom), 1.0f);
}
