#pragma once
#include <Core/Command/ICommandContext.h>

namespace SHEngine {

	// @brief 描画用のコマンドキューとコマンドリストを管理する。描画先の切り替えも行う
	class DirectCommandContext : public ICommandContext {
	public:

		void Initialize(DXDevice* device, int initCmdObjNum = 2);

		Command::WaitFence MiddleExecute() override;

		void SetRenderTarget(Screen::IDisplay* display, bool clear = true, bool setViewPort = true);

		Screen::IDisplay* GetRenderTarget() const { return renderTarget_; }

	private:

		Screen::IDisplay* renderTarget_ = nullptr;

	};
}

using DCC = SHEngine::DirectCommandContext;
