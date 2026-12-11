#pragma once
#include <Core/Command/ICommandContext.h>

namespace SHEngine {

	// @brief ComputeShader用のコマンドキューとコマンドリストを管理する
	class ComputeCommandContext : public ICommandContext {
	public:

		void Initialize(DXDevice* device, int initCmdObjNum = 2);

	private:

	};

}

using CCC = SHEngine::ComputeCommandContext;
