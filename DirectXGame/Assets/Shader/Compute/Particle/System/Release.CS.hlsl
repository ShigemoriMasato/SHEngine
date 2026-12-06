cbuffer ParticleCount : register(b0)
{
    uint size;
}

StructuredBuffer<uint> indexList : register(t0);

RWStructuredBuffer<int> freeListIndex : register(u0);
RWStructuredBuffer<uint> freeList : register(u1);
RWStructuredBuffer<float> scales : register(u2);

[numthreads(256, 1, 1)]
void main(uint3 DTid : SV_DISPATCHTHREADID)
{
    uint index = DTid.x;
    uint id = index < size ? indexList[index] : 0xffffffff;
    bool active = id != 0xffffffff;

    uint want = WaveActiveCountBits(active);
    uint offset = WavePrefixCountBits(active);

    int begin = 0;
    if(WaveIsFirstLane())
    {
        InterlockedAdd(freeListIndex[0], (int)want, begin);
    }
    begin = WaveReadLaneFirst(begin);

    if(!active)
    {
        return;
    }

    freeList[begin + offset] = id;
    scales[id] = 0.0f;
}
