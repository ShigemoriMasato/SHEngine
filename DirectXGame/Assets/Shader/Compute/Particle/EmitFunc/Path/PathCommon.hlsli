// 曲線(ベジエ)に沿って部品構成(PathProfile)のパーティクルを配置するシェーダーの共通部分
// (Particle::PathEmit::SetupPathEmit から設定される)
//
// パーティクルの並び (indexList の番号):
//   [連続の部品 ...][周期の部品 ...][余り(scale 0 で隠す)]
// 部品ごとの開始位置 particleOffset はこの通し番号。parts も 連続 → 周期 の順に並んでいる
//
// 座標の約束: ローカル座標は x: 右, y: 上, z: 前(曲線の進む向き)。出力はエミッターのローカル空間

cbuffer ParticleCount : register(b0)
{
    uint particleCount;
};

// C++ の Particle::PathEmit::GPUConfig と同じ並び
cbuffer PathEmitConfig : register(b1)
{
    float particleScale;
    uint frameCount;            // frames の数
    uint closed;                // 1 なら閉じた曲線 (距離がループする)
    float pathLength;           // 曲線の全長[m]

    float frameSpacing;         // frames の間隔[m]
    uint seed;
    uint maxAttempts;           // 連続: マスクの外を引いたときの引き直し回数の上限
    uint continuousPartCount;   // parts[0, continuousPartCount) が連続

    uint continuousParticleCount;   // 連続の部品のパーティクルの合計 (= 周期の部品の開始位置)
    uint periodicPartCount;         // parts[continuousPartCount, +periodicPartCount) が周期
    uint periodicParticleCount;     // 周期の部品のパーティクルの合計
    uint configPadding;
};

// C++ の BezierFrame と同じ並び (48 byte)
struct BezierFrame
{
    float3 position;
    float3 tangent;
    float3 up;
    float3 right;
};

static const uint kPartFlagInvert = 1u << 0;   // 連続: マスクの内外を反転
static const uint kPartFlagFlipX = 1u << 1;    // 連続: マスクを左右反転
static const uint kPartFlagFlipY = 1u << 2;    // 連続: マスクを上下反転
static const uint kPartFlagBend = 1u << 3;     // 周期: モデルを曲線に沿って曲げる

static const uint kNoTexture = 0xFFFFFFFFu;

// C++ の Particle::PathEmit::GPUPart と同じ並び (96 byte)
struct PathEmitPart
{
    uint particleOffset;    // 通し番号での開始位置
    uint particleCount;
    uint textureIndex;      // 連続: マスクのバインドレス番号 (kNoTexture なら断面全体)
    uint flags;             // kPartFlag*

    float begin;            // 連続: 範囲の開始[m] / 周期: 1個目の位置[m]
    float end;              // 連続: 範囲の終了[m]
    float interval;         // 周期: 間隔[m]
    uint sampleOffset;      // 周期: samples の開始位置

    uint samplesPerInstance;    // 周期: 1個あたりのパーティクル数 (= samples の数)
    uint channel;               // 連続: マスクに使うチャンネル (0:R 1:G 2:B 3:A)
    float threshold;            // 連続: この値以上を「中」とみなす
    float partPadding0;

    float2 offset;          // 連続: 断面の中心のローカル位置 (x, y)
    float2 size;            // 連続: 断面の幅と高さ[m]

    float rotationCos;      // 連続: 断面内の回転
    float rotationSin;
    float2 partPadding1;

    float4 color;
};

StructuredBuffer<uint> indexList : register(t0);
StructuredBuffer<BezierFrame> frames : register(t1);
StructuredBuffer<PathEmitPart> parts : register(t2);

RWStructuredBuffer<float3> positions : register(u0);
RWStructuredBuffer<float3> rotations : register(u1);
RWStructuredBuffer<float> scales : register(u2);
RWStructuredBuffer<float16_t4> color : register(u3);

uint Hash(inout uint x)
{
    x ^= x >> 16;
    x *= 0x7feb352d;
    x ^= x >> 15;
    x *= 0x846ca68b;
    x ^= x >> 16;
    return x;
}

// [0, 1)
float Rand01(inout uint state)
{
    return (Hash(state) >> 8) * (1.0f / 16777216.0f);
}

uint MakeRandomState(uint index)
{
    uint state = seed ^ (index * 0x9E3779B9u);
    Hash(state);
    return state;
}

// 距離 s のフレーム (C++ の BezierFrameLUT::Sample と同じ)。閉じた曲線ならループ、開いた曲線なら両端で止める
BezierFrame SampleFrame(float s)
{
    BezierFrame result = frames[0];
    if (frameCount < 2 || frameSpacing <= 0.0f)
    {
        return result;
    }

    if (closed != 0)
    {
        s = s - floor(s / pathLength) * pathLength;
    }
    else
    {
        s = clamp(s, 0.0f, pathLength);
    }

    float f = s / frameSpacing;
    uint i = min(uint(f), frameCount - 2);
    float a = saturate(f - float(i));
    BezierFrame f0 = frames[i];
    BezierFrame f1 = frames[i + 1];

    result.position = lerp(f0.position, f1.position, a);
    result.tangent = normalize(lerp(f0.tangent, f1.tangent, a));
    result.up = normalize(lerp(f0.up, f1.up, a));
    result.right = normalize(lerp(f0.right, f1.right, a));
    return result;
}

// 距離 s の位置で、断面上のローカル位置 (x, y) を曲線上へ写す
float3 MapCrossSection(float s, float2 local)
{
    BezierFrame frame = SampleFrame(s);
    return frame.position + frame.right * local.x + frame.up * local.y;
}

// [begin, begin + count) に index が入る部品を探す (部品は少ないので線形探索)
// @return 見つからなければ false
bool FindPart(uint firstPart, uint partCount, uint index, out PathEmitPart part)
{
    for (uint i = 0; i < partCount; ++i)
    {
        PathEmitPart candidate = parts[firstPart + i];
        if (index >= candidate.particleOffset && index < candidate.particleOffset + candidate.particleCount)
        {
            part = candidate;
            return true;
        }
    }
    part = parts[firstPart];
    return false;
}

void WriteParticle(uint index, float3 position, float scale, float4 particleColor)
{
    uint localIndex = indexList[index];
    positions[localIndex] = position;
    rotations[localIndex] = float3(0.0f, 0.0f, 0.0f);
    scales[localIndex] = scale;
    color[localIndex] = float16_t4(particleColor);
}

void HideParticle(uint index)
{
    uint localIndex = indexList[index];
    scales[localIndex] = 0.0f;
    color[localIndex] = float16_t4(0.0f, 0.0f, 0.0f, 0.0f);
}
