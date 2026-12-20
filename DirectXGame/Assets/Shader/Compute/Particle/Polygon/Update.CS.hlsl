RWStructuredBuffer<uint> freeList : register(u0);
RWStructuredBuffer<uint> freeListIndex : register(u1);
RWStructuredBuffer<float> currentTime : register(u2);
RWStructuredBuffer<float3> position : register(u3);
RWStructuredBuffer<float16_t4> color : register(u4);

StructuredBuffer<int> indexList : register(t0);
StructuredBuffer<float3> basePositions : register(t1);
StructuredBuffer<float3> velocities : register(t2);

cbuffer MaxParticle : register(b0) {
    uint maxParticleNum;
}

cbuffer LifeTime : register(b1) {
    float lifeTime;
}

cbuffer deltaTime : register(b2) {
    float deltaTime;
}

[numthreads(128, 1, 1)]
void main(uint3 DTid : SV_DispatchThreadID) {
    uint index = DTid.x;
    if (index >= maxParticleNum) return;

    currentTime[index] += deltaTime;
    int globalIndex = indexList[index];
    float3 pos = position[globalIndex];

    //Positionが初期値のままなら何もしない
    static const float minValue = 1.175494351E-38;
    if(pos.x == minValue) return;
    
    //Pool側の情報をいじる場合はglobalを使用する
    position[globalIndex] += velocities[index] * deltaTime;
    color[globalIndex].a = float16_t(1.0 - (currentTime[index] / lifeTime));

    if (currentTime[index] >= lifeTime) {
        uint freeIndex;
        InterlockedAdd(freeListIndex[0], 1, freeIndex);
        freeList[freeIndex + 1] = index;
        position[globalIndex] = float3(minValue, minValue, minValue);
    }
}
