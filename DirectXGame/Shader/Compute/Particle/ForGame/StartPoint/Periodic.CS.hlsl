// 周期配置: モデルを一定間隔で曲線に沿って並べ、その内部にパーティクルを配置する
// スレッド j は 通し番号 continuousParticleCount + j を担当する。
// Dispatch数は ComputeTrigger の数 "PathPeriodic" (= パーティクル数 - continuousParticleCount)。
// 周期の部品の後ろ(余り)も担当し、scale 0 で隠す
//
// samples には、部品ごとに「モデル内部の点を、部品のローカル調整(スケール → 回転 → 位置)まで済ませたもの」が
// samplesPerInstance 個ずつ入っている (CPU で事前計算)。同じ部品の各個体は同じ点の並びを使う
//
// 1. 部品内の番号から 何個目のモデルか(instance) と 何番目の点か(sample) を決める
// 2. instance の位置 s0 = begin + interval * instance
// 3. bend なら z を曲線上の距離として使い曲げる。そうでなければ s0 のフレームでそのまま置く

#include "PathCommon.hlsli"

StructuredBuffer<float3> samples : register(t3);

[numthreads(128, 1, 1)]
void main(uint3 DTid : SV_DispatchThreadID)
{
    uint index = continuousParticleCount + DTid.x;
    if (index >= particleCount)
    {
        return;
    }

    // 余り
    if (DTid.x >= periodicParticleCount || periodicPartCount == 0 || frameCount == 0)
    {
        HideParticle(index);
        return;
    }

    PathEmitPart part;
    if (!FindPart(continuousPartCount, periodicPartCount, index, part) || part.samplesPerInstance == 0)
    {
        HideParticle(index);
        return;
    }

    // 1.
    uint local = index - part.particleOffset;
    uint instance = local / part.samplesPerInstance;
    uint sampleIndex = local % part.samplesPerInstance;
    float3 p = samples[part.sampleOffset + sampleIndex];

    // 2.
    float s0 = part.begin + part.interval * float(instance);

    // 3.
    float3 position;
    if ((part.flags & kPartFlagBend) != 0)
    {
        position = MapCrossSection(s0 + p.z, p.xy);
    }
    else
    {
        BezierFrame frame = SampleFrame(s0);
        position = frame.position + frame.right * p.x + frame.up * p.y + frame.tangent * p.z;
    }

    WriteParticle(index, position, particleScale, part.color);
}
