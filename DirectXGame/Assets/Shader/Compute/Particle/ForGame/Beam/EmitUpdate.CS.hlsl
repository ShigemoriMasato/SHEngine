// Particle update contract follows the shared particle pool:
// thread i operates on position/scales/color[indexList[i]].
cbuffer ParticleCount : register(b0) { uint particleCount; };
StructuredBuffer<uint> indexList : register(t0);
RWStructuredBuffer<float3> position : register(u0);
RWStructuredBuffer<float> scales : register(u1);
RWStructuredBuffer<float16_t4> color : register(u2);

cbuffer BeamConfig : register(b1) {
    float emissionRate;       // default 1,000,000 particles/second
    float emissionRemainder;  // whole particles to emit this dispatch
    float innerRadius;        // > 0 leaves the beam core empty
    float outerRadius;
    float3 startPoint;
    float particleRadius;
    float3 endPoint;
    uint emissionCursor;      // first pool-relative slot to overwrite this dispatch
    float4 colorMultiplier;
    uint seed;
};

cbuffer DeltaTime : register(b2)
{
    float deltaTime;
}

Texture2D<float4> colorTexture : register(t1);
SamplerState colorSampler : register(s0);

static const float PI = 3.14159265358979323846f;
uint Hash(uint x) { x ^= x >> 16; x *= 0x7feb352d; x ^= x >> 15; x *= 0x846ca68b; x ^= x >> 16; return x; }
float Random01(inout uint s) { s = Hash(s); return (s >> 8) * (1.0f / 16777216.0f); }

[numthreads(128, 1, 1)]
void main(uint3 DTid : SV_DispatchThreadID) {
    uint i = DTid.x;
    if (i >= particleCount) return;

    uint poolIndex = indexList[i];
    // Existing particles translate along the configured beam axis. No age or
    // lifetime is used: a slot is replaced solely by the circular emission cursor.
    float3 axis = endPoint - startPoint;
    float axisLength = length(axis);
    if (scales[poolIndex] > 0.0f && axisLength > 1.0e-6f)
        position[poolIndex] += (axis / axisLength) * (max(deltaTime, 0.0f) * axisLength * max(emissionRate, 0.0f) / max((float)particleCount, 1.0f));

    // CPU computes floor(rate * dt + fractionalRemainder) and advances the
    // remainder. Limit work to this invocation's assigned indices.
    uint birthCount = min((uint)max(emissionRemainder, 0.0f), particleCount);
    if (i >= birthCount || particleCount == 0) return;
    uint relativeSlot = (emissionCursor + i) % particleCount;
    uint dst = indexList[relativeSlot];

    if (axisLength <= 1.0e-6f) { scales[dst] = 0.0f; return; }
    uint rng = Hash(seed ^ relativeSlot);
    float along = Random01(rng);
    float theta = Random01(rng) * 2.0f * PI;
    float radial = sqrt(lerp(innerRadius * innerRadius, outerRadius * outerRadius, Random01(rng)));
    float3 n = axis / axisLength;
    float3 helper = abs(n.y) < 0.95f ? float3(0, 1, 0) : float3(1, 0, 0);
    float3 u = normalize(cross(n, helper));
    float3 v = cross(n, u);
    position[dst] = lerp(startPoint, endPoint, along) + radial * (cos(theta) * u + sin(theta) * v);
    scales[dst] = max(particleRadius, 0.0f);
    float4 textureColor = colorTexture.SampleLevel(colorSampler, float2(along, theta / (2.0f * PI)), 0);
    color[dst] = float16_t4(textureColor * colorMultiplier);
}
