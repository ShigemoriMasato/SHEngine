cbuffer AllocateSize : register(b0)
{
    uint size;
};

cbuffer EmitterID : register(b1)
{
    uint emitterID;
}

StructuredBuffer<uint32_t> freeList : register(t0);

RWStructuredBuffer<int32_t> freeListIndex : register(u0);
RWStructuredBuffer<uint32_t> indexList : register(u1);
RWStructuredBuffer<uint32_t> parentIndices : register(u2);

static const uint loopCount = 32;

[numthreads(256, 1, 1)]
void main(uint3 DTid : SV_DispatchThreadID)
{
    uint i = DTid.x;
    bool active = i < size;

    // wave内で何個ほしいのか、自分は何番目か
    uint want = WaveActiveCountBits(active);    // waveの中でactiveの総数を数える
    uint offset = WavePrefixCountBits(active);   // waveの中で自分より前のactiveがいくつあるか数える

    // 1スレッドだけアトミックを実行する
    int begin = 0;      // 1フレーム目以外は具体的な値が入らず、WaveReadLaneFirstで詰む可能性があるため初期化しないと危ない
    if(WaveIsFirstLane())
    {
        InterlockedAdd(freeListIndex[0], -(int)want, begin);
    }
    // 先ほど実行したWaveのbeginのデータを頂戴する
    begin = WaveReadLaneFirst(begin);

    // FreeListのキャパを考慮したとき、実際に確保できる数。本来の要求数を超過しないように考慮して0~wantに収める
    int available = clamp(begin, 0, (int)want);
    // キャパが欲しい数より小さい場合
    if(WaveIsFirstLane() && (int)want > available)
    {
        // キャパオーバーになっている分を返却する
        InterlockedAdd(freeListIndex[0], (int)want - available);
    }

    // これはEmitter側の数より実行数が多かった時分のreturn
    if(!active) return;

    // IndexListへの割り当て
    if((int)offset < available){
        uint id = freeList[begin - available + offset];
        indexList[i] = id;
        parentIndices[id] = emitterID;
    }else{
        // キャパオーバーでindexを取得できなかったため、0xffffffff(無効の数字)を入力する
        indexList[i] = 0xffffffff;
    }
}
