#pragma once
#include "PSOConfig.h"
#include "ShelfManager.h"
#include <DirectXTex/d3dx12.h>

namespace SHEngine::PSO {

	/// @brief メッシュシェーダー用のPSO設定
	struct ConfigMSType {
		std::string ms = "";
		std::string as = "";
		std::string ps = "";

		BlendStateID blendID[8] = {};
		RootSignatureConfig rootConfig = {};
		RasterizerID rasterizerID = RasterizerID::Fill;
		Topology topology = Topology::Triangle;
		DepthStencilID depthStencilID = DepthStencilID::Default;
		uint32_t rtvNum = 1;
		DXGI_FORMAT rtvFormats[8] = {};
		DXGI_FORMAT dsvFormat = DXGI_FORMAT_D32_FLOAT;

		bool operator==(const ConfigMSType& other) const {
			return ms == other.ms &&
				ps == other.ps &&
				std::equal(std::begin(blendID), std::end(blendID), std::begin(other.blendID)) &&
				rootConfig == other.rootConfig &&
				rasterizerID == other.rasterizerID &&
				topology == other.topology &&
				depthStencilID == other.depthStencilID &&
				rtvNum == other.rtvNum;
		}
		bool operator!=(const ConfigMSType& other) const {
			return !(*this == other);
		}
		bool operator<(const ConfigMSType& other) const {
			if (rootConfig != other.rootConfig) return rootConfig < other.rootConfig;
			for (size_t i = 0; i < 8; ++i) {
				if (blendID[i] != other.blendID[i]) return blendID[i] < other.blendID[i];
			}
			if (ms != other.ms) return ms < other.ms;
			if (ps != other.ps) return ps < other.ps;
			if (as != other.as) return as < other.as;
			if (rtvNum != other.rtvNum) return rtvNum < other.rtvNum;
			if (rasterizerID != other.rasterizerID) return rasterizerID < other.rasterizerID;
			if (depthStencilID != other.depthStencilID) return depthStencilID < other.depthStencilID;
			if (topology != other.topology) return topology < other.topology;
			if (dsvFormat != other.dsvFormat) return dsvFormat < other.dsvFormat;
			for (int i = 0; i < 8; ++i) {
				if (rtvFormats[i] != other.rtvFormats[i]) return rtvFormats[i] < other.rtvFormats[i];
			}
			return false;
		}
	};

	// MeshShaderを使用するPSOを管理するクラス
	class ManagerMSType {
	public:

		ManagerMSType(DXDevice* device, ShelfManager* shelfManager);

		void Initialize();

		/// @brief PSOを設定する。初めて使用するPSOの場合は作成する
		bool SetPSO(const ConfigMSType& config, ID3D12GraphicsCommandList* cmdList);

	private:

		struct PipelineStateStream {
			CD3DX12_PIPELINE_STATE_STREAM_ROOT_SIGNATURE rootSignature;
			CD3DX12_PIPELINE_STATE_STREAM_AS as;
			CD3DX12_PIPELINE_STATE_STREAM_MS ms;
			CD3DX12_PIPELINE_STATE_STREAM_PS ps;
			CD3DX12_PIPELINE_STATE_STREAM_BLEND_DESC blend;
			CD3DX12_PIPELINE_STATE_STREAM_DEPTH_STENCIL depth;
			CD3DX12_PIPELINE_STATE_STREAM_RASTERIZER rasterizer;
			CD3DX12_PIPELINE_STATE_STREAM_RENDER_TARGET_FORMATS rtvFormats;
			CD3DX12_PIPELINE_STATE_STREAM_DEPTH_STENCIL_FORMAT dsvFormat;
			CD3DX12_PIPELINE_STATE_STREAM_SAMPLE_DESC sampleDesc;
			CD3DX12_PIPELINE_STATE_STREAM_SAMPLE_MASK sampleMask;
			CD3DX12_PIPELINE_STATE_STREAM_PRIMITIVE_TOPOLOGY primitiveType;
		};

		DXDevice* device_ = nullptr;  ///< DirectX12デバイス

		ShelfManager* shelfManager_ = nullptr;  ///< シェルフマネージャー
		std::map<ConfigMSType, Microsoft::WRL::ComPtr<ID3D12PipelineState>> psoMap_;  ///< PSOの設定とID3D12PipelineStateのマップ

	};

}
