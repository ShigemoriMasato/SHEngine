#pragma once
#include <Compute/Graph/ComputeTrigger.h>
#include <Render/Buffer/BufferContainer.h>
#include <bit>
#include <cstdint>
#include <string>

// EmitFunc(Trigger に処理を設定する関数)で共通に使う小物
namespace Particle::EmitFunc {

	/// @brief trigger に argumentName で Bind 済みのバッファが条件に合えば使い回し、合わなければ container に bufferName で作る
	/// @param grow true なら作るときに要素数を2の累乗に切り上げる(大きさが変わりやすいバッファで、作り直しの回数を減らす)
	/// @note 同じ trigger で設定し直しても、大きさが足りる限りGPUリソースは増えない。
	///       足りずに作り直した場合、古いバッファは container に残る(Request で写し取った引数が参照している可能性があるため消さない)
	inline SHEngine::GPUBuffer* ReuseOrCreate(SHEngine::ComputeTrigger* trigger, SHEngine::BufferContainer* container,
		BufferType type, size_t stride, uint32_t num, const std::string& argumentName, const std::string& bufferName, bool grow = false) {
		num = num == 0 ? 1 : num;
		const auto& buffers = trigger->GetArguments().buffers;
		if (auto it = buffers.find(argumentName); it != buffers.end() && it->second) {
			SHEngine::GPUBuffer* buffer = it->second;
			if (buffer->GetBufferType() == uint8_t(type) && buffer->GetStrideInBytes() == stride && buffer->GetNum() >= num) {
				return buffer;
			}
		}
		if (grow) {
			num = std::bit_ceil(num);
		}
		return container->Create(type, stride, num, BufferNum::Single, bufferName);
	}

}
