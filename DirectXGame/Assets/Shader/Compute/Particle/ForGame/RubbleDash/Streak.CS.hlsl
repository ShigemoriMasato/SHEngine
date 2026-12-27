// 流れる光の筋と、地面の筋。速いほど長く明るくなる
// 位置は番号と流れた距離だけで決まる
#include "Common.hlsli"

static const uint kAirCount = 1500;
static const float kLength = 160.0f;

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

    uint seed = Hash(index + 1u);
    const float start = Rand01(seed) * kLength;
    const bool isAir = index < kAirCount;

    float3 position;
    float parallax = 1.0f;
    float bright;
    float size;
    float streak;
    if (isAir)
    {
        const float a = Rand01(seed) * kTwoPi;
        const float r = 13.0f + 28.0f * Rand01(seed);
        position.xy = float2(cos(a) * r, 9.0f + sin(a) * r * 0.8f);
        parallax = 1.0f + 0.6f * Rand01(seed);
        bright = 0.8f * speedFeel;
        size = 0.05f;
        streak = 1.0f + 13.0f * speedFeel;
    }
    else
    {
        position.xy = float2((Rand01(seed) * 2.0f - 1.0f) * 70.0f, 0.05f);
        bright = 0.25f + 0.45f * speedFeel;
        size = 0.1f;
        streak = 1.0f + 9.0f * speedFeel;
    }

    float z = start - travel * parallax;
    z -= floor(z / kLength) * kLength;
    position.z = z - 20.0f;

    const float edge = saturate(min(z, kLength - z) / 20.0f);
    const float side = saturate((distance(position.xy, cameraPosition.xy) - 3.0f) / 4.0f);
    bright *= edge * side;
    if (bright < 0.02f || position.y < 0.0f)
    {
        Hide(id);
        return;
    }
    Write(id, position, size, float3(0.5f, 0.75f, 1.0f) * bright, bright * 0.7f, float3(0.0f, 0.0f, -streak));
}
