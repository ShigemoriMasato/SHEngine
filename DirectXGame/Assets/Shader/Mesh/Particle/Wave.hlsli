// パーティクルの波 (描画時にだけ見た目の位置と大きさをずらす。位置のバッファは書き換えない)
// Quad / Plane / Cube の MS で PARTICLE_WAVE を define したときに include される (QuadWave.MS.hlsl など)
// 値は ParticleWave (GameEngine/Particle/ParticleWave.h) が b2 に送る
//
// origin を中心に XZ 平面上の半径 front の円が広がり、縁が通り過ぎた粒から順に見えていく。
// 見えた粒は、その瞬間から cycles 回だけ上下に揺れて、元の位置で止まる (出現するときだけ波打つ)
//   revealedTime = time - distanceXZ / expandSpeed   … その粒に縁が届いてからの秒数
//   phase        = min(revealedTime * expandSpeed / length, cycles)
//   offset.y     = amplitude * sin(2π * phase)
//   (縁と一緒に、間隔 length の波が外へ進んでいくように見える。cycles が 0.5 の倍数なら揺れ終わりで 0 に戻る)
// settledRadius より内側の粒は、広がり始める前から見えていたので揺らさない
// revealWidth > 0 なら、円の外の粒を隠し、縁から revealWidth[m] かけて大きさを 0 → 1 にする

#ifndef PARTICLE_WAVE_HLSLI
#define PARTICLE_WAVE_HLSLI

cbuffer ParticleWave : register(b2)
{
    float3 waveOrigin;          // 波の中心 (ワールド)
    float waveFront;            // 見えている範囲の半径 [m]。0 以下なら範囲なし

    float waveTime;             // 半径 0 から expandSpeed で広がったとみなした経過秒数
    float waveExpandSpeed;      // 範囲が広がる速さ [m/s]
    float waveAmplitude;        // 波の高さ [m]
    float waveLength;           // 波の間隔 [m]

    float waveCycles;           // 出現してから揺れる回数 (0.5 刻み)
    float waveRevealWidth;      // 0 より大きければ、範囲の外の粒を隠す (大きさが 1 になるまでの距離 [m])
    float waveSettledRadius;    // この半径より内側は揺らさない [m]
    float wavePadding;
};

static const float kParticleWaveTwoPi = 6.28318530718f;

/// @param worldCenter 粒の中心のワールド座標 (親行列をかけた後)
/// @param offset ワールド空間でのずれ (親行列の後に足す)
/// @param reveal 大きさにかける倍率 (0~1)
void EvaluateParticleWave(float3 worldCenter, out float3 offset, out float reveal)
{
    offset = float3(0.0f, 0.0f, 0.0f);

    const bool useReveal = waveRevealWidth > 0.0f;
    const float distanceXZ = length(worldCenter.xz - waveOrigin.xz);
    const float behind = waveFront - distanceXZ;
    if (waveFront <= 0.0f || behind < 0.0f)
    {
        reveal = useReveal ? 0.0f : 1.0f;
        return;
    }

    reveal = useReveal ? smoothstep(0.0f, waveRevealWidth, behind) : 1.0f;

    if (distanceXZ < waveSettledRadius)
    {
        return;
    }

    const float expandSpeed = max(waveExpandSpeed, 1e-3f);
    const float revealedTime = max(waveTime - distanceXZ / expandSpeed, 0.0f);
    const float frequency = expandSpeed / max(waveLength, 1e-3f);
    const float phase = min(revealedTime * frequency, waveCycles);
    offset.y = waveAmplitude * sin(phase * kParticleWaveTwoPi);
}

#endif
