// 連続配置: マスクテクスチャの断面を、曲線に沿って押し出した形にパーティクルを配置する
// スレッド i は 通し番号 i (連続の部品の範囲 [0, continuousParticleCount)) を担当する。
// Dispatch数は ComputeTrigger の数 "PathContinuous" (= continuousParticleCount)
//
// 1. 部品の範囲 [begin, end] を担当数で等分し、自分の区間の中で乱数で距離 s を決める (層化して偏りを減らす)
// 2. 断面上の uv を乱数で選び、マスクの「中」なら採用。外なら maxAttempts 回まで引き直す
// 3. uv → 断面のローカル位置 (x, y) → 距離 s のフレームで曲線上へ

#include "PathCommon.hlsli"

// マスクテクスチャ (TextureData::GetHandle() の番号で引く)
Texture2D<float4> textures[] : register(t8);

// uv(左上原点)のマスクが「中」か
bool IsInsideMask(PathEmitPart part, float2 uv)
{
    if (part.textureIndex == kNoTexture)
    {
        return true;
    }

    if ((part.flags & kPartFlagFlipX) != 0)
    {
        uv.x = 1.0f - uv.x;
    }
    if ((part.flags & kPartFlagFlipY) != 0)
    {
        uv.y = 1.0f - uv.y;
    }

    Texture2D<float4> mask = textures[NonUniformResourceIndex(part.textureIndex)];
    uint width, height;
    mask.GetDimensions(width, height);
    uint2 texel = min(uint2(uv * float2(width, height)), uint2(width, height) - 1);
    float4 value = mask.Load(int3(texel, 0));

    bool inside = value[min(part.channel, 3u)] >= part.threshold;
    return (part.flags & kPartFlagInvert) != 0 ? !inside : inside;
}

// 断面の uv(左上原点) → ローカル位置 (x: 右, y: 上)。PathPartEditor の断面プレビューと同じ向き
float2 CrossSectionLocal(PathEmitPart part, float2 uv)
{
    float2 p = float2(uv.x - 0.5f, 0.5f - uv.y) * part.size;
    return part.offset + float2(
        p.x * part.rotationCos - p.y * part.rotationSin,
        p.x * part.rotationSin + p.y * part.rotationCos);
}

[numthreads(128, 1, 1)]
void main(uint3 DTid : SV_DispatchThreadID)
{
    uint index = DTid.x;
    if (index >= particleCount || index >= continuousParticleCount || continuousPartCount == 0 || frameCount == 0)
    {
        return;
    }

    PathEmitPart part;
    if (!FindPart(0, continuousPartCount, index, part))
    {
        HideParticle(index);
        return;
    }

    uint state = MakeRandomState(index);

    // 1. 距離 (層化)
    uint local = index - part.particleOffset;
    float t = (float(local) + Rand01(state)) / float(max(part.particleCount, 1u));
    float s = lerp(part.begin, part.end, t);

    // 2. 断面上の位置 (マスクの中を引くまで引き直す)
    bool found = false;
    float2 uv = float2(0.5f, 0.5f);
    for (uint attempt = 0; attempt < max(maxAttempts, 1u); ++attempt)
    {
        uv = float2(Rand01(state), Rand01(state));
        if (IsInsideMask(part, uv))
        {
            found = true;
            break;
        }
    }

    // マスクがほとんど空で見つからなかったものは隠す
    if (!found)
    {
        HideParticle(index);
        return;
    }

    // 3. 曲線上へ
    WriteParticle(index, MapCrossSection(s, CrossSectionLocal(part, uv)), particleScale, part.color);
}
