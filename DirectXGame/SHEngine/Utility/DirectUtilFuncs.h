#pragma once
#include <wrl.h>
#include <d3d12.h>

namespace SHEngine {

	/// @brief 終了時にD3D12オブジェクトの解放漏れを報告する
	struct D3DResourceLeakChecker {
		~D3DResourceLeakChecker();
	};

	namespace Func {


		/// @brief Uploadヒープにバッファを作る(CPUから書き込める)
		ID3D12Resource* CreateBufferResource(ID3D12Device* device, size_t sizeInBytes);
		/// @brief Defaultヒープに、UAVとして使えるバッファを作る
		ID3D12Resource* CreateUAVResource(ID3D12Device* device, size_t bufferSize);
		/// @brief GPUの結果をCPUで読むためのReadbackヒープのバッファを作る
		ID3D12Resource* CreateReadBackResource(ID3D12Device* device, size_t bufferSize);

		/// @brief リソースバリアを積み、stateBefore を stateAfter に更新する。同じ状態なら何もしない
		void InsertBarrier(ID3D12GraphicsCommandList* commandList, D3D12_RESOURCE_STATES stateAfter, D3D12_RESOURCE_STATES& stateBefore, ID3D12Resource* pResource,
			D3D12_RESOURCE_BARRIER_TYPE type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION, D3D12_RESOURCE_BARRIER_FLAGS flags = D3D12_RESOURCE_BARRIER_FLAG_NONE);

		/// @brief UAVへの書き込みが終わるのを待つバリアを積む
		void InsertUAVBarrier(ID3D12GraphicsCommandList* commandList, ID3D12Resource* pResource);
	}
}