#pragma once
#include <Particle/System/ParticleProcessor.h>
#include <Particle/System/ParticleRenderer.h>
#include <Particle/Emitter.h>
#include <stack>

// @brief GPUパーティクルの管理。粒のデータ・空き管理・更新・描画をまとめ、Emitterを生成する
class ParticleSystem {
public:

	// @param parent バッファ一覧上の親コンテナ(所有権は渡さない)。nullptrなら最上位に "ParticleSystem" グループとして表示される
	ParticleSystem(uint32_t particleCount, bool isCube = false, SHEngine::BufferContainer* parent = nullptr);

	void Initialize(ICC* icc);
	void Update(ICC* icc);
	void Draw(DCC* dcc);

	// @param name エミッターの名前。ComputeGraphの名前("Particle/<name>/...")に使われる。空なら "Emitter<番号>"
	// @note 同じ名前のエミッターはComputeGraphを共有する(Bindした引数はエミッターごと)
	Particle::Emitter* CreateEmitter(int countNum, ICC* icc, const std::string& name = "");

	void SetCamera(const Camera* camera);

	// @brief GpuProfilerで、描画時間を表示する位置。"/" で区切ると階層になる (例: "StartPoint/[描画] field")
	// @note 描画は全エミッターをまとめて行うため、エミッターごとには分けられない
	void SetDrawProfilePath(const std::string& path) { drawProfilePath_ = path; }

	// ---- 描画設定 ----

	// @brief MeshShaderを差し替える。Assets/Shader/以下を指定 (.hlsl まで含める)。デフォルトは isCube なら "Mesh/Particle/Cube.MS.hlsl"、そうでなければ "Mesh/Particle/Quad.MS.hlsl"
	// @note ASとバッファは変わらないので、元のMSに合わせること
	//       - 1グループの粒の数: Cubeは16、Quadは64 (ASが起動するグループ数と対になっている)
	//       - t0: Positions / t1: Scales / t2: ParentIndices / t3: ParentMatrices / b0: MaxNum / b1: Camera
	//       - 出力はPixelShaderの入力 (PSInput) と揃える
	void SetMeshShader(const std::string& ms) { renderer_->SetMeshShader(ms); }
	// @brief PixelShaderを差し替える。Assets/Shader/以下を指定 (.hlsl まで含める)。デフォルトは "Game/GPUParticle.PS.hlsl"
	// @note 入力は PSInput { float4 position : SV_POSITION; uint instanceID : INSTANCE0; }、出力は SV_TARGET(色) と SV_TARGET1(ブラーマスク)
	void SetPixelShader(const std::string& ps) { renderer_->SetPixelShader(ps); }
	// @brief MeshShaderで使用するCBV/SRV/UAVを追加する。
	// @note SRVの t0~t3 と CBVの b0~b1 は予約済み (SetMeshShader の説明を参照)。予約済みのレジスタを指定した場合は何もしない
	void SetMSBuffer(BufferType bufferType, int registerNumber, SHEngine::GPUBuffer* buffer) { renderer_->SetMSBuffer(bufferType, registerNumber, buffer); }
	// @brief MeshShaderにセットしたバッファを外す
	void EraseMSBuffer(BufferType bufferType, int registerNumber) { renderer_->EraseMSBuffer(bufferType, registerNumber); }
	// @brief MeshShaderで、粒の rotations (StructuredBuffer<float3>) を使えるようにする (Surface.MS.hlsl の法線など)
	void SetMSRotationBuffer(int registerNumber = 4) { renderer_->SetMSBuffer(BufferType::SRV, registerNumber, data_.rotations); }
	// @brief PixelShaderで使用するCBV/SRV/UAVを追加する。
	// @note SRVの t0 はパーティクルの色 (StructuredBuffer<float16_t4>) で予約済みのため、t1 以降を使うこと
	void SetPSBuffer(BufferType bufferType, int registerNumber, SHEngine::GPUBuffer* buffer) { renderer_->SetPSBuffer(bufferType, registerNumber, buffer); }
	// @brief PixelShaderで使用するCBV/SRV/UAVを、startRegisterから連番で追加する。
	void SetPSBuffers(BufferType bufferType, int startRegister, const std::vector<SHEngine::GPUBuffer*>& buffers) { renderer_->SetPSBuffers(bufferType, startRegister, buffers); }
	// @brief ブレンドモードを設定する。デフォルトは Add
	// @param index 対象のレンダーターゲット番号。負の値なら全てのレンダーターゲット (色とブラーマスク) に設定する
	void SetBlendMode(SHEngine::PSO::BlendStateID blendMode, int index = -1) { renderer_->SetBlendMode(blendMode, index); }
	// @brief PixelShaderでテクスチャ (t8~) を使用するかどうか
	void SetUseTexture(bool useTexture) { renderer_->SetUseTexture(useTexture); }
	// @brief Samplerの設定 (PSO::SamplerID の OR)
	void SetSampler(uint32_t samplerFlag) { renderer_->SetSampler(samplerFlag); }
	void SetSampler(SHEngine::PSO::SamplerID samplerFlag) { renderer_->SetSampler(uint32_t(samplerFlag)); }

	// @brief 描画用のGPUBuffer作成に使えるコンテナ
	SHEngine::BufferContainer* GetBufferContainer() const { return container_; }

private:

	uint32_t GetNextEmitterID();
	void ReleaseEmitter(Particle::Emitter* emitter, ICC* icc);

	SHEngine::BufferContainer* container_ = nullptr;

	Particle::Data data_;
	Particle::FreeList freeList_;

	std::unique_ptr<Particle::Processor> processor_;
	std::unique_ptr<Particle::Renderer> renderer_;

	std::vector<std::unique_ptr<Particle::Emitter>> emitters_;

	std::stack<uint32_t> releasedEmitterIDs_;
	uint32_t nextEmitterID_ = 0;

	std::string drawProfilePath_ = "未分類/[描画] ParticleSystem";
};
