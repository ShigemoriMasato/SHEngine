#pragma once
#include <Compute/ComputeObject.h>
#include <Particle/System/ParticleData.h>
#include <Particle/System/ParticleProcessor.h>
#include <Compute/Graph/ComputeTrigger.h>
#include <map>

namespace Particle {

	// @brief パーティクルを発生させる単位。ComputeGraphのトリガーで発生・更新の処理を差し替えられる
	class Emitter {
	public:

		// @param name エミッターの名前。ComputeGraphの名前("Particle/<name>/<Trigger名>")やResourceウィンドウのグループ名になる
		Emitter(uint32_t emitterID, uint32_t particleCount, Data* data, FreeList* freeList, Processor* processor, ICC* icc, SHEngine::BufferContainer* container, const std::string& name);

		// ---- ComputeGraph ----
		// 作成したComputeTriggerには、パーティクル共通のバッファが既定として設定される。
		//   b0: ParticleCount / t0: IndexList / u0: Positions / u1: Rotations / u2: Scales / u3: Colors
		// 同じ名前の引数としてもBindされ、数 "Particles" (このエミッターのパーティクル数) もSetCountされる。
		// それ以外のバッファは、返されたComputeTriggerにBindする。

		// @brief ComputeGraphを実行するComputeTriggerを作成する。グラフ名は "Particle/<エミッター名>/<triggerName>"
		// @return 作成した(作成済みならそれを返す)ComputeTrigger。エミッターが所有する
		SHEngine::ComputeTrigger* CreateTrigger(const std::string& triggerName);
		// @brief 作成済みのComputeTrigger。なければnullptr
		SHEngine::ComputeTrigger* GetTrigger(const std::string& triggerName) const;
		// @brief 毎フレームUpdateで実行するグラフを設定する(なければ作成する)
		SHEngine::ComputeTrigger* SetUpdateGraph(const std::string& triggerName);
		// @brief 次のUpdateで1回だけグラフを実行する。Processorの準備前に呼んでもよい
		// @note 呼び出した時点でBindされている引数を写し取って実行する。同じフレームに何度Requestしても、
		//       それぞれRequest時点のバッファで実行される(Requestの後にBindし直してよい)
		void Request(const std::string& triggerName);

		// @brief エミッターを破棄し、メモリを開放する。次のParticleSystemのUpdateで実行される。
		void Release();

		const std::string& GetName() const { return name_; }

		// @brief 実行順 [Requestされたグラフ(Request順) -> UpdateGraph]
		// @note 自分のタイミングで実行したい処理は、CreateTriggerしたComputeTriggerを直接Fireする
		void Update(uint32_t processorKey, ICC* icc);

		void SetParentMatrix(const Matrix4x4& matrix);

		// デバッグ用。このエミッターが所有するすべてのBufferを取り出す。
		std::vector<SHEngine::GPUBuffer*> GetBuffer() const;

		uint32_t GetParticleCount() const { return countNum_; }
		uint32_t GetID() const { return id_; }
		// @brief このエミッターのバッファを所有する子コンテナ(親コンテナのCreateChildで作られたもの)
		SHEngine::BufferContainer* GetBufferContainer() const { return bufferContainer_; }
		SHEngine::GPUBuffer* GetIndexList() const { return indexList_; }
		SHEngine::GPUBuffer* GetCountBuffer() const { return countBuffer_; }
		bool IsReleased() const { return isReleased_; }

	private:

		Data* data_;

		// バッファを所有する子コンテナ(所有者は親コンテナ)
		SHEngine::BufferContainer* bufferContainer_ = nullptr;

		SHEngine::GPUBuffer* indexList_;
		SHEngine::GPUBuffer* countBuffer_;
		SHEngine::GPUBuffer* emitterID_;

		// ComputeGraph
		std::string name_;
		// GpuProfilerでの表示位置。作成時のGpuProfileScopeで決まる
		std::string profilePath_;
		std::map<std::string, std::unique_ptr<SHEngine::ComputeTrigger>> triggers_;
		SHEngine::ComputeTrigger* updateTrigger_ = nullptr;

		// Requestされたグラフと、Request時点の引数
		struct PendingRequest {
			SHEngine::ComputeTrigger* trigger = nullptr;
			SHEngine::ComputeArguments arguments;
		};
		std::vector<PendingRequest> requests_;

		const uint32_t countNum_;
		const uint32_t processorKey_;
		const uint32_t id_;

		Processor* processor_ = nullptr;

		bool isReleased_ = false;
	};

}
