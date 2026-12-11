#pragma once
#include "CommandSet.h"
#include <Core/FrameCounter.h>

namespace SHEngine::Screen {
	class IDisplay;
}

namespace SHEngine::Command {

	/// @brief フレームごとに切り替えて使う複数のコマンドリストをまとめたもの
	class Object {
	public:

		Object(DXDevice* device, Type type, int listNum);
		~Object();
		
		/// @brief コマンドを積めるかどうか
		bool CanExecute();

		/// @brief コマンドリストをリセットして、コマンドを積める状態にする(実行できる状態でなかったら実行できるまで待つ)
		void ResetCommandList();

		/// @brief コマンドリストを取得
		ID3D12GraphicsCommandList6* GetCommandList() { return commandLists_[currentIndex_ % uint32_t(commandLists_.size())]->GetCommandList(); }

		/// @brief このフレームで使用するコマンドリストのインデックスを取得
		uint32_t GetCurrentID() const { return currentIndex_ % uint32_t(commandLists_.size()); }

		/// @brief 現在の状態を簡単に文字列であらわす
		std::string Log() const;

	private:

		friend class Queue;

		/// @brief コマンドリストをクローズして、実行できる状態にする
		void Close();

		/// @brief GPUの処理がすべて終わるのを待機する
		void WaitForAllCommandListIdle();

		/// @brief CommandListを実行する
		void Execute(std::vector<ID3D12CommandList*>& cmdLists);

		void SetFence(WaitFence fence);

		void WaitFenceInCPU();

		Type type_;
		std::vector<std::unique_ptr<DXList>> commandLists_;
		DXDevice* device_ = nullptr;

		//コマンドリストの状態管理
		enum class State {
			Close,		// コマンドリストがクローズされている状態。コマンドを積めない
			Open,		// コマンドリストがオープンされている状態。コマンドを積める
		} state_ = State::Close;


		friend class SHEngine::FrameCounter;
		static void SetCurrentIndex(uint32_t frame) {
			currentIndex_ = frame;
		}
		static inline uint32_t currentIndex_ = 0;
	};

}

//コマンドオブジェクトのエイリアス
using CmdObj = SHEngine::Command::Object;
