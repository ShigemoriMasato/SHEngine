#pragma once
#include <Core/Command/CommandObject.h>
#include <Core/Command/SHCmdQueue.h>
#include "Measure/MeasureShaderTime.h"

namespace SHEngine {

	/// @brief コマンドキューとコマンドリストを管理する基底。描画用・Compute用で共通の処理を持つ
	class ICommandContext {
	public:

		virtual ~ICommandContext() = default;

		/// @brief コマンドを積むためのコマンドオブジェクトを準備する
		void BeginFrame();

		/// @brief コマンドを実行して、CmdObjを切り替え。GPUが処理を終えるのを待つためのフェンスを返す
		virtual Command::WaitFence MiddleExecute();

		/// @brief コマンドを実行する
		void EndFrame();

		// @brief コマンドキューの生ポインタの取得
		ID3D12CommandQueue* GetCommandQueue() const { return queue_->GetQueue(); }

		// @brief GPUの処理がすべて終わるのを待つ
		void StopGPU() { queue_->StopGPU(); }

		/// @brief 他のキューのフェンスを、このキューがGPU上で待つ
		void WaitFenceInGPU(const Command::WaitFence& waitFence) { queue_->WaitFenceInGPU(waitFence); }

		/// @brief フェンスに到達するまでCPUを止めて待つ
		void WaitFenceInCPU(const Command::WaitFence& waitFence) { queue_->WaitFenceInCPU(waitFence); }

		ID3D12GraphicsCommandList6* GetCommandList() const { return cmdObjects_[currentCmdObjIndex_]->GetCommandList(); }

		uint32_t GetCurrentID() const { return cmdObjects_[currentCmdObjIndex_]->GetCurrentID(); }

	public:// 計測関係

		/// @brief GPU処理時間の計測を開始する。EndTimeStampと対にして使い、入れ子にできる
		void BeginTimeStamp(std::string name);

		/// @brief 直前のBeginTimeStampの計測を終了する
		void EndTimeStamp();

		double GetTimeStampResult(std::string name);

	protected:

		/// @brief 派生クラスのInitializeから呼ぶ共通の初期化
		void PrivateInitialize(DXDevice* device, Command::Type type, int initCmdObjNum = 2);

		CmdObj* GetCurrentCmdObj() const { return cmdObjects_[currentCmdObjIndex_].get(); }

	private:

		std::unique_ptr<Command::Queue> queue_ = nullptr;

		std::vector<std::unique_ptr<CmdObj>> cmdObjects_;

		int currentCmdObjIndex_ = 0;

		std::vector<Command::WaitFence> lastWaitFence_ = {};

		DXDevice* device_ = nullptr;

		Command::Type type_ = Command::Type::Direct;

		std::unique_ptr<MeasureShaderTime> measureShaderTime_ = nullptr;

	};
}

using ICC = SHEngine::ICommandContext;
