#pragma once
#include <Core/Command/ICommandContext.h>

namespace SHEngine {

	class DirectCommandContext : public ICommandContext {
	public:

		void Initialize(DXDevice* device, int initCmdObjNum = 2);

	private:

	};
}
