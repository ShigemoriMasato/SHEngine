// 光の柱 (Pillar) と細い糸の暖簾 (Curtain) で共通の設定・柱の形・プレイヤーに押しのけられる動き

cbuffer ParticleCount : register(b0)
{
    uint particleCount;
};

// InteractAreaRenderer::PillarGPUConfig と同じ並び
cbuffer PillarConfig : register(b1)
{
    float radius;       // エリアの半径
    float height;       // エリアの高さ
    float spin;         // 柱全体の回転角
    float twist;        // 下端から上端までのねじれ角

    float flare;        // 上の開き具合
    float closing;      // 頭上の閉じ具合 (0 ~ 1)
    float white;        // insideColor になった割合 (0 ~ 1)
    float pulse;        // 昇る光の高さ (0: 下端 / 1: 上端)

    float3 targetPosition;  // プレイヤーの位置 (エリアの底の中心から)
    float deltaTime;

    float4 outsideColor;    // プレイヤーが外にいるときの色
    float4 insideColor;     // プレイヤーが中にいるときの色
    float4 nearColor;       // プレイヤーの近くの粒の色

    uint resetPart;     // 1 なら、押しのけの動きを初期化する
    float3 padding;
};

StructuredBuffer<uint> indexList : register(t0);

RWStructuredBuffer<float3> positions : register(u0);
RWStructuredBuffer<float> scales : register(u2);
RWStructuredBuffer<float16_t4> colors : register(u3);

// 粒ごとの、プレイヤーに押しのけられる動き (InteractAreaRenderer::PartState と同じ並び)
struct PartState
{
    float3 offset;      // 押しのけられたずれ
    float3 velocity;    // その速度
};
RWStructuredBuffer<PartState> partStates : register(u4);

static const float kPi = 3.14159265359f;

// ---- 押しのけ方 ----
static const float kPartRadius = 1.3f;      // プレイヤーのまわりにあく穴の半径
static const float kPartSqueeze = 3.0f;     // 穴の半径の何倍までの粒が、外へ寄せられるか
static const float kPartOpenRate = 30.0f;   // 押し開く速さ

// ---- 近くの強調 ----
static const float kNearVerticalScale = 1.8f;   // 上下の距離を何倍に数えるか。大きいほど、プレイヤーの高さだけが目立つ

// 高さ h (0: 下端 / 1: 上端) での柱の半径
float GetRadius(float h)
{
    float openTop = 1.0f + flare * h * h;                       // 上へ行くほど開く
    float closeTop = 1.0f - closing * pow(h, 2.6f) * 0.97f;     // 上のほうだけ急に閉じる
    return radius * openTop * closeTop;
}

// 高さ h での、柱の底からの実際の高さ
float GetHeight(float h)
{
    return h * height * (1.0f - closing * 0.12f);
}

// 縦線・糸の角度。柱の回転とねじれを加える
float GetLineAngle(float baseAngle, float h)
{
    return baseAngle + twist * h + spin;
}

// プレイヤーへの近さ (0 ~ 1)。上下は早めに弱まり、プレイヤーの高さが分かるようにする
float GetNearness(float3 position, float inner, float outer)
{
    float3 difference = position - targetPosition;
    difference.y *= kNearVerticalScale;
    return 1.0f - smoothstep(inner, outer, length(difference));
}

// 目標のずれ。プレイヤーから離れる向きへ、3D で押しのける
float3 GetPartTarget(float3 position)
{
    float3 fromPlayer = position - targetPosition;
    float dist = length(fromPlayer);
    float range = kPartRadius * kPartSqueeze;
    // プレイヤーの中心ちょうどでは向きが決まらないので動かさない
    if (dist >= range || dist < 1e-4f)
    {
        return float3(0.0f, 0.0f, 0.0f);
    }
    // 近いほど大きく、範囲の端で 0 になる。穴の縁に寄せ集まる
    return fromPlayer / dist * kPartRadius * (1.0f - dist / range);
}

// ずれを目標へ動かす。押し開くときは速く、戻るときはゆっくり揺れながら閉じる
float3 UpdatePart(uint index, float3 target, float h)
{
    PartState state = partStates[index];
    if (resetPart != 0)
    {
        state.offset = target;
        state.velocity = float3(0.0f, 0.0f, 0.0f);
    }
    else if (length(target) > length(state.offset) || dot(target, state.offset) < 0.0f)
    {
        // 押し開く。回っている糸が穴を横切るときも、すぐ反対側へ抜けるように速く動かす
        state.offset = lerp(state.offset, target, 1.0f - exp(-kPartOpenRate * deltaTime));
        state.velocity = float3(0.0f, 0.0f, 0.0f);
    }
    else
    {
        // 戻る。上から吊られているように、下のほうほど遅れる
        float stiffness = lerp(40.0f, 110.0f, h);
        float damping = 5.5f;
        state.velocity += ((target - state.offset) * stiffness - state.velocity * damping) * deltaTime;
        state.offset += state.velocity * deltaTime;
    }
    partStates[index] = state;
    return state.offset;
}

// 押しのけを反映した位置
float3 ApplyPart(uint index, float3 position, float h)
{
    return position + UpdatePart(index, GetPartTarget(position), h);
}
