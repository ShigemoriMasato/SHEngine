#pragma once
#include <Compute/Graph/ComputeTrigger.h>
#include <Render/Buffer/BufferContainer.h>
#include <bit>
#include <cstdint>
#include <string>
#include <vector>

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

	/// @brief Vose の方法で Walker の Alias テーブルを作る (weights に比例した確率で O(1) で選べる)
	inline void BuildAliasTable(const std::vector<double>& weights, std::vector<float>& probability, std::vector<uint32_t>& alias) {
		const size_t n = weights.size();
		probability.assign(n, 1.0f);
		alias.resize(n);
		for (size_t i = 0; i < n; ++i) {
			alias[i] = uint32_t(i);
		}

		double sum = 0.0;
		for (double w : weights) {
			sum += w;
		}
		if (n == 0 || !(sum > 0.0)) {
			return;
		}

		std::vector<double> scaled(n);
		std::vector<uint32_t> underFull;
		std::vector<uint32_t> overFull;
		for (size_t i = 0; i < n; ++i) {
			scaled[i] = weights[i] * double(n) / sum;
			(scaled[i] < 1.0 ? underFull : overFull).push_back(uint32_t(i));
		}

		while (!underFull.empty() && !overFull.empty()) {
			const uint32_t s = underFull.back();
			underFull.pop_back();
			const uint32_t l = overFull.back();
			probability[s] = float(scaled[s]);
			alias[s] = l;
			scaled[l] = (scaled[l] + scaled[s]) - 1.0;
			if (scaled[l] < 1.0) {
				overFull.pop_back();
				underFull.push_back(l);
			}
		}
		// 残ったものは誤差で 1 付近になっているだけなので、確率 1 (自分自身) のままにする
	}

}
