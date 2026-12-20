// 霧 ⑤ 粒の移動
//   - 風向きマップから自分の位置の風を取り、水平方向の速度を風に近づける
//     平面(planeY)から高さが離れるほど風は効かなくなる (ガウス + プレイヤーの球の断面の、大きい方)
//   - 粒ごとに風への乗りやすさ・減衰をばらつかせ、同じ場所の粒が別々にほどけて散るようにする
//   - 風が強い所ほど細かい乱れ(curl noise)を足し、上下にも散らす
//   - 範囲の外に出た粒は風を受けず、自分の勢いで飛んでから、ばねで戻る
//   - 元の位置へのばねで、霧の形に戻ろうとする
//   - プレイヤーの球の中に入った粒は、球の表面まで押し出す
#include "FogCommon.hlsli"

StructuredBuffer<float2> fluidVelocity : register(t0);
StructuredBuffer<float3> basePositions : register(t1);
RWStructuredBuffer<float3> positions : register(u0);
RWStructuredBuffer<float3> velocities : register(u1);
RWStructuredBuffer<float4> colors : register(u2);

// ============================================================
// ノイズ
// ============================================================

float HashLattice(int3 p)
{
    uint h = Pcg(uint(p.x) ^ Pcg(uint(p.y) ^ Pcg(uint(p.z) ^ seed)));
    return float(h) / 4294967296.0f;
}

// なめらかな値ノイズ (-1～1)
float ValueNoise(float3 p)
{
    int3 i = int3(floor(p));
    float3 f = p - floor(p);
    float3 u = f * f * (3.0f - 2.0f * f);

    float n000 = HashLattice(i + int3(0, 0, 0));
    float n100 = HashLattice(i + int3(1, 0, 0));
    float n010 = HashLattice(i + int3(0, 1, 0));
    float n110 = HashLattice(i + int3(1, 1, 0));
    float n001 = HashLattice(i + int3(0, 0, 1));
    float n101 = HashLattice(i + int3(1, 0, 1));
    float n011 = HashLattice(i + int3(0, 1, 1));
    float n111 = HashLattice(i + int3(1, 1, 1));

    float nx00 = lerp(n000, n100, u.x);
    float nx10 = lerp(n010, n110, u.x);
    float nx01 = lerp(n001, n101, u.x);
    float nx11 = lerp(n011, n111, u.x);
    float n = lerp(lerp(nx00, nx10, u.y), lerp(nx01, nx11, u.y), u.z);
    return n * 2.0f - 1.0f;
}

// 水平の乱れ: ノイズを「流れの関数」として回転させた速度 (curl noise)
// 発散のない流れになるので、粒が1点に集まったり穴があいたりせず、細かく渦を巻いて散る
// 戻り値は (x, 上下, z)。上下は別のノイズ
float3 Turbulence(float3 position)
{
    float t = time * turbulenceSpeed;
    float2 p = position.xz * turbulenceScale;
    float py = position.y * turbulenceScale;
    const float h = 0.05f;

    // 高さで模様を少しずらし、上下の層が同じ動きにならないようにする
    float psiXp = ValueNoise(float3(p.x + h, p.y + py * 0.5f, t));
    float psiXm = ValueNoise(float3(p.x - h, p.y + py * 0.5f, t));
    float psiZp = ValueNoise(float3(p.x, p.y + h + py * 0.5f, t));
    float psiZm = ValueNoise(float3(p.x, p.y - h + py * 0.5f, t));
    float dPsiDx = (psiXp - psiXm) / (2.0f * h);
    float dPsiDz = (psiZp - psiZm) / (2.0f * h);

    float vertical = ValueNoise(float3(p.x + 37.2f, py + 11.7f, t + 5.3f));
    return float3(dPsiDz, vertical * verticalScatter, -dPsiDx);
}

// ============================================================

[numthreads(FOG_THREADS, 1, 1)]
void main(uint3 DTid : SV_DispatchThreadID)
{
    uint index = DTid.x;
    if (index >= particleCount)
    {
        return;
    }

    float3 position = positions[index];
    float3 velocity = velocities[index];
    float3 basePosition = basePositions[index];
    float pushRadius = playerRadius * pushRadiusScale;

    // ---- 粒ごとのばらつき (毎フレーム同じ値になるよう、番号と種から作る) ----
    uint state = Pcg(index ^ Pcg(seed + 0x9E3779B9u));
    float follow01 = Random01(state) * 2.0f - 1.0f;
    float damping01 = Random01(state) * 2.0f - 1.0f;
    float influence01 = Random01(state) * 2.0f - 1.0f;
    float followScale = max(1.0f + particleVariation * follow01, 0.05f);
    float dampingScale = max(1.0f + particleVariation * damping01, 0.05f);
    float influenceScale = max(1.0f + particleVariation * influence01, 0.0f);

    // ---- 風 ----
    float2 gridPosition = WorldToGrid(position.xz);
    // 範囲の端の2マスで風の効きを0にしていく。外に出た粒は風を受けず、勢いで飛ぶ
    float edgeFade = saturate(DistanceFromGridEdge(gridPosition) * 0.5f);
    float2 fluid = SampleVelocity(fluidVelocity, gridPosition);
    float2 wind = fluid * windInfluence * influenceScale;

    float dy = position.y - planeY;
    float weight = exp(-dy * dy / (thickness * thickness));
    if (pushRadius > 0.0f)
    {
        // その高さで球を水平に切った断面の大きさ (赤道で1、上下の端で0)
        weight = max(weight, saturate(1.0f - dy * dy / (pushRadius * pushRadius)));
    }
    weight *= edgeFade;

    float follow = (1.0f - exp(-windFollowRate * followScale * deltaTime)) * weight;
    velocity.xz += (wind - velocity.xz) * follow;

    // ---- 細かい乱れ: その場所の風が強いほど強く (静かな所は静かなまま) ----
    float windSpeed = length(fluid) * weight;
    velocity += Turbulence(position) * (turbulence * windSpeed * deltaTime);

    // ---- 元の位置へのばね ----
    velocity += (basePosition - position) * springStiffness * deltaTime;
    velocity *= exp(-particleDamping * dampingScale * deltaTime);
    position += velocity * deltaTime;

    // ---- プレイヤーの球から押し出す ----
    float3 fromPlayer = position - playerPosition;
    float distance = length(fromPlayer);
    if (pushRadius > 0.0f && distance < pushRadius)
    {
        float3 normal = distance > 1e-4f ? fromPlayer / distance : float3(0.0f, 1.0f, 0.0f);
        position = playerPosition + normal * pushRadius;
        // 球に向かう速さはなくし、球が押す分だけ一緒に動く
        float relative = dot(velocity - playerVelocity, normal);
        velocity -= normal * min(relative, 0.0f);
    }

    positions[index] = position;
    velocities[index] = velocity;

    // 速く散っている粒ほど薄くする (ちぎれて消えていくように見せる)
    float speed = length(velocity);
    colors[index] = float4(fogColor.rgb, fogColor.a * lerp(1.0f, 0.45f, saturate(speed * 0.25f)));
}
