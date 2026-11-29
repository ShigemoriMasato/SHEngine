
cbuffer ParticleCount : register(b0)
{
    uint particleCount;
}

StructuredBuffer<uint> indexList : register(t0);
StructuredBuffer<float3> src : register(t1);

RWStructuredBuffer<float3> dist : register(u0);

[numthreads(128, 1, 1)]
void main(uint3 DTid : SV_DispatchThreadID)
{
    int index = DTid.x;
    if (index >= particleCount) 
    {
        return;
    }

    //Poolからlocalのpositionにデータをコピーする
    uint useIndex = indexList[index];
    dist[index] = src[useIndex];
}