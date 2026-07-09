RWStructuredBuffer<float32_t3> positions : register(u0);

StructuredBuffer<uint32_t> indexList : register(t0);
StructuredBuffer<float32_t3> vertexList : register(t1);

cbuffer VertexNum : register(b0) {
    uint vertexNum;
}

[numthreads(128, 1, 1)]
void main(uint3 DTid : SV_DispatchThreadID) {
    uint index = DTid.x;
    if (index >= vertexNum) return;

    uint id = indexList[index];
    positions[id] = vertexList[index];
}
