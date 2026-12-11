#pragma once
#include <cstdint>

namespace SHEngine {

	/// @brief 経過フレーム数を数え、GPUBufferとCommand::Objectに現在のフレームを伝える
	class FrameCounter {
	public:

		void Initialize();
		void Update();

	private:

		uint32_t frame_ = 0;

	};

}
