// 海の粒の描画 (AS): 1スレッドで MS を16グループ起動する (1グループ64粒 → 1スレッド1024粒)
// OceanSystem.cpp の kParticlesPerASThread と合わせる
struct Payload
{
    uint threadID;
};

[numthreads(1, 1, 1)]
void main(uint3 dispatchThreadID : SV_DispatchThreadID)
{
    Payload p;
    p.threadID = dispatchThreadID.x;
    DispatchMesh(16, 1, 1, p);
}
