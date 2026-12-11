#include "GPUBuffer.h"
#include <Utility/DirectUtilFuncs.h>
#include <Utility/ConvertString.h>
#include <DirectXTex/d3dx12.h>
#include <format>
#include <string_view>
#include <unordered_set>

SHEngine::GPUBuffer::GPUBuffer(BufferType bufferType, size_t strideInBytes, uint32_t num, BufferNum bufferNum) {
	sizeInBytes_ = strideInBytes * num;
	strideInBytes_ = strideInBytes;
	num_ = num;

	bufferType_ = uint8_t(bufferType);

	auto HasBuffer = [&](BufferType t) noexcept -> bool {
		return (bufferType_ & static_cast<uint8_t>(t)) != 0u;
		};

	UINT alignmentSize = (sizeInBytes_ + 255) & ~255;
	//CBV以外はアライメントしない
	if (!HasBuffer(BufferType::CBV)) {
		alignmentSize = UINT(sizeInBytes_);
	}

	uint32_t castedBufferNum = uint32_t(bufferNum);
	if (bufferNum == BufferNum::MatchSwapChain) {
		castedBufferNum = device_->GetBufferCount();
	}

	resources_.reserve(castedBufferNum);
	mappedData_.reserve(castedBufferNum);
	currentState_.resize(castedBufferNum, D3D12_RESOURCE_STATE_COMMON);

	bufferType_ = uint8_t(bufferType);

	//UAVが含まれている場合はDEFAULT、そうでない場合はUPLOADにする。
	auto heapType = ((uint8_t(bufferType) & BufferType::UAV) ? D3D12_HEAP_TYPE_DEFAULT : D3D12_HEAP_TYPE_UPLOAD);

	for (uint32_t i = 0; i < castedBufferNum; ++i) {
		D3D12_HEAP_PROPERTIES heapProperties{};
		heapProperties.Type = heapType;
		D3D12_RESOURCE_DESC bufferResourceDesc{};
		bufferResourceDesc.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER;
		bufferResourceDesc.Width = alignmentSize;
		bufferResourceDesc.Height = 1;
		bufferResourceDesc.DepthOrArraySize = 1;
		bufferResourceDesc.MipLevels = 1;
		bufferResourceDesc.SampleDesc.Count = 1;
		bufferResourceDesc.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;

		//UAVバッファの場合はフラグを追加する
		if (bufferType_ & BufferType::UAV) {
			bufferResourceDesc.Flags = D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS;
		}

		auto& bufferResource = resources_.emplace_back().res;

		HRESULT hr = device_->GetDevice()->GetDeviceRemovedReason();
		assert(SUCCEEDED(hr));

		hr = device_->GetDevice()->CreateCommittedResource(&heapProperties, D3D12_HEAP_FLAG_NONE,
			&bufferResourceDesc, D3D12_RESOURCE_STATE_COMMON, nullptr,
			IID_PPV_ARGS(&bufferResource));
		if (FAILED(hr)) {
			logger_->error("Failed to create GPUBuffer resource. hr: {}", hr);
			HRESULT hr2 = device_->GetDevice()->GetDeviceRemovedReason();
			logger_->error("Device removed reason: {}", hr2);
			assert(false);
		}

		if ((bufferType_ & BufferType::UAV) == 0) {
			auto& mapped = mappedData_.emplace_back();
			hr = bufferResource->Map(0, nullptr, &mapped);
		}
	}

	assert(bufferType_ & 0b111);	//SRV/CBV/UAVのどれかが指定されていること

	if (HasBuffer(BufferType::CBV)) {
		for (uint32_t i = 0; i < castedBufferNum; ++i) {
			descriptorHandles_[BufferType::CBV].push_back(static_cast<D3D12_GPU_DESCRIPTOR_HANDLE>(resources_[i].res->GetGPUVirtualAddress()));
		}
	}

	if (HasBuffer(BufferType::SRV)) {
		for (uint32_t i = 0; i < castedBufferNum; ++i) {
			auto& res = resources_[i].res;

			// SRVハンドルの取得
			std::unique_ptr<SRVHandle>& srvHandle = srvHandles_.emplace_back();
			srvHandle = std::make_unique<SRVHandle>();
			srvHandle->UpdateHandle(device_->GetSRVManager());

			// ParticleDataのSRV作成
			D3D12_SHADER_RESOURCE_VIEW_DESC srvDesc{};
			srvDesc.Format = DXGI_FORMAT_UNKNOWN;
			srvDesc.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
			srvDesc.ViewDimension = D3D12_SRV_DIMENSION_BUFFER;
			srvDesc.Buffer.FirstElement = 0;
			srvDesc.Buffer.Flags = D3D12_BUFFER_SRV_FLAG_NONE;
			srvDesc.Buffer.NumElements = num;
			srvDesc.Buffer.StructureByteStride = UINT(strideInBytes_);

			device_->GetDevice()->CreateShaderResourceView(res.Get(), &srvDesc, srvHandle->GetCPU());

			descriptorHandles_[BufferType::SRV].push_back(srvHandle->GetGPU());
		}
	}

	if (HasBuffer(BufferType::UAV)) {
		for (uint32_t i = 0; i < castedBufferNum; ++i) {
			auto& res = resources_[i].res;

			// UAVハンドルの取得
			std::unique_ptr<SRVHandle>& uavHandle = uavHandles_.emplace_back();
			uavHandle = std::make_unique<SRVHandle>();
			uavHandle->UpdateHandle(device_->GetSRVManager());

			// ParticleDataのUAV作成
			D3D12_UNORDERED_ACCESS_VIEW_DESC uavDesc{};
			uavDesc.Format = DXGI_FORMAT_UNKNOWN;
			uavDesc.ViewDimension = D3D12_UAV_DIMENSION_BUFFER;
			uavDesc.Buffer.FirstElement = 0;
			uavDesc.Buffer.NumElements = num;
			uavDesc.Buffer.CounterOffsetInBytes = 0;
			uavDesc.Buffer.Flags = D3D12_BUFFER_UAV_FLAG_NONE;
			uavDesc.Buffer.StructureByteStride = UINT(strideInBytes_);

			device_->GetDevice()->CreateUnorderedAccessView(res.Get(), nullptr, &uavDesc, uavHandle->GetCPU());

			descriptorHandles_[BufferType::UAV].push_back(uavHandle->GetGPU());
		}
	}
}

D3D12_GPU_DESCRIPTOR_HANDLE SHEngine::GPUBuffer::GetGPUDescriptorHandle(BufferType type) const {
	if (type == BufferType::CBV) {
		return { resources_[currentIndex_ % resources_.size()].res->GetGPUVirtualAddress() };
	}
	auto it = descriptorHandles_.find(type);
	assert(it != descriptorHandles_.end());
	uint32_t bufferIndex = currentIndex_ % resources_.size();
	return it->second.at(bufferIndex);
}

D3D12_CPU_DESCRIPTOR_HANDLE SHEngine::GPUBuffer::GetCPUDescriptorHandle(BufferType type) const {
	if (!(bufferType_ & type)) {
		assert(false && "BufferType is not available");
		return {};
	}

	if (type == BufferType::CBV) {
		return { resources_[currentIndex_ % resources_.size()].res->GetGPUVirtualAddress() };
	}
	uint32_t bufferIndex = currentIndex_ % resources_.size();
	if (type == BufferType::SRV) {
		return srvHandles_.at(bufferIndex)->GetCPU();
	} else if (type == BufferType::UAV) {
		return uavHandles_.at(bufferIndex)->GetCPU();
	}
	assert(false && "Invalid BufferType");
	return {};
}

void SHEngine::GPUBuffer::CopyBuffer(const void* data, size_t dataSize, [[maybe_unused]] std::source_location location) {
	//安全性担保
	assert(dataSize <= sizeInBytes_);
	if (bufferType_ & BufferType::UAV) {
		assert(false && "Cant copy data to UAV buffer");
		return;
	}

#ifndef SH_RELEASE
	// 同一フレームで使用(Flush)した後の書き換えを検出する。Flush前の書き換えは最後の値が使われるだけなので問題ない
	if (copyRecordFrame_ != currentIndex_) {
		copyRecordFrame_ = currentIndex_;
		copyRecords_.clear();
	}
	const bool afterFlush = lastFlushFrame_ == currentIndex_;
	copyRecords_.push_back({ location, afterFlush });
	if (afterFlush) {
		ReportMultiWrite();
	}
#endif

	// 所有を持つバイト配列にコピーして保持する（呼び出し元の寿命に依存しない）
	nextData_.clear();
	nextData_.assign(reinterpret_cast<const uint8_t*>(data), reinterpret_cast<const uint8_t*>(data) + dataSize);
}

void SHEngine::GPUBuffer::TransitionBarrier(ShaderType shaderType, BufferType bufferType) {
	// シェーダーの種類 × バッファの種類 → 遷移先のステート
	static const std::unordered_map<ShaderType, std::unordered_map<BufferType, D3D12_RESOURCE_STATES>> states = {
		{
			ShaderType::VERTEX_SHADER, {
				{BufferType::CBV, D3D12_RESOURCE_STATE_VERTEX_AND_CONSTANT_BUFFER},
				{BufferType::SRV, D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE},
				{BufferType::UAV, D3D12_RESOURCE_STATE_UNORDERED_ACCESS}
			}
		}, {
			ShaderType::PIXEL_SHADER, {
				{BufferType::CBV, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE},
				{BufferType::SRV, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE},
				{BufferType::UAV, D3D12_RESOURCE_STATE_UNORDERED_ACCESS}
			}
		}, {
			ShaderType::COMPUTE_SHADER, {
				{BufferType::CBV, D3D12_RESOURCE_STATE_VERTEX_AND_CONSTANT_BUFFER},
				{BufferType::SRV, D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE},
				{BufferType::UAV, D3D12_RESOURCE_STATE_UNORDERED_ACCESS}
			}
		}, {
			ShaderType::MESH_SHADER, {
				{BufferType::CBV, D3D12_RESOURCE_STATE_VERTEX_AND_CONSTANT_BUFFER},
				{BufferType::SRV, D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE},
				{BufferType::UAV, D3D12_RESOURCE_STATE_UNORDERED_ACCESS}
			}
		},
		{
			ShaderType::AMPLIFICATION_SHADER, {
				{BufferType::CBV, D3D12_RESOURCE_STATE_VERTEX_AND_CONSTANT_BUFFER},
				{BufferType::SRV, D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE},
				{BufferType::UAV, D3D12_RESOURCE_STATE_UNORDERED_ACCESS}
			}
		}
	};

	nextState_ = states.at(shaderType).at(bufferType);
}

SHEngine::GPUBuffer::~GPUBuffer() {
	DeferredReleaseQueue* queue = DeferredReleaseQueue::Get();
	if (!queue) {
		// エンジン終了後はGPUが停止しているので、そのまま解放する
		return;
	}

	std::vector<Microsoft::WRL::ComPtr<ID3D12Resource>> resources;
	resources.reserve(resources_.size());
	for (auto& resource : resources_) {
		if (resource.res) {
			resources.push_back(std::move(resource.res));
		}
	}

	std::vector<std::unique_ptr<SRVHandle>> descriptors;
	descriptors.reserve(srvHandles_.size() + uavHandles_.size());
	for (auto& handle : srvHandles_) {
		descriptors.push_back(std::move(handle));
	}
	for (auto& handle : uavHandles_) {
		descriptors.push_back(std::move(handle));
	}

	queue->Push(std::move(resources), std::move(descriptors));
}

void SHEngine::GPUBuffer::SetName(const std::string& name) {
	name_ = name;
	for (size_t i = 0; i < resources_.size(); ++i) {
		if (!resources_[i].res) {
			continue;
		}
		std::string resourceName = resources_.size() > 1 ? name_ + " [" + std::to_string(i) + "]" : name_;
		resources_[i].res->SetName(ConvertString(resourceName).c_str());
	}
}

void SHEngine::GPUBuffer::TransitionBarrier(D3D12_RESOURCE_STATES nextState) {
	nextState_ = nextState;
}

void SHEngine::GPUBuffer::Flush(ID3D12GraphicsCommandList* cmdList) {
	uint32_t bufferIndex = currentIndex_ % resources_.size();
	//UAVが含まれていない場合は値をコピーする
	if (!(bufferType_ & BufferType::UAV) && !mappedData_.empty()) {
		std::memcpy(mappedData_[bufferIndex], nextData_.data(), nextData_.size());
#ifndef SH_RELEASE
		lastFlushFrame_ = currentIndex_;
#endif
	}

	//同じだった場合の処理と過去の状態の更新は関数内に含まれている
	if (resources_[bufferIndex].res && cmdList) {
		// 読み取り専用の状態同士で、現在の状態が要求された状態を既に含んでいる場合は切り替えない。
		// (例: ALL_SHADER_RESOURCE / GENERIC_READ の時に PIXEL_SHADER_RESOURCE を要求された)
		// バインドレス(t8~)で参照されるテクスチャの状態を崩さないために必要。
		constexpr D3D12_RESOURCE_STATES kReadStates = D3D12_RESOURCE_STATE_GENERIC_READ;
		D3D12_RESOURCE_STATES current = currentState_[bufferIndex];
		if (nextState_ != 0 && (nextState_ & ~kReadStates) == 0 && (current & ~kReadStates) == 0 &&
			(current & nextState_) == nextState_) {
			return;
		}

		if (currentState_[bufferIndex] == D3D12_RESOURCE_STATE_UNORDERED_ACCESS && isUAVBarrier_) {
			// UAVバリアを挿入する
			Func::InsertUAVBarrier(cmdList, resources_[bufferIndex].res.Get());
		}

		Func::InsertBarrier(cmdList, nextState_, currentState_[bufferIndex], resources_[bufferIndex].res.Get());
	}
}

void SHEngine::GPUBuffer::ReportMultiWrite() {
#ifndef SH_RELEASE
	multiWriteRecords_ = copyRecords_;
	multiWriteFrame_ = currentIndex_;

	auto fileName = [](const char* path) {
		std::string_view view(path);
		size_t slash = view.find_last_of("/\\");
		return slash == std::string_view::npos ? view : view.substr(slash + 1);
		};

	// 同じ呼び出し箇所の組み合わせは1回だけ警告する(毎フレームのログ埋め尽くし防止)
	std::string key = name_ + "|";
	std::string detail;
	for (const auto& record : copyRecords_) {
		key += std::format("{}:{};", record.location.file_name(), record.location.line());
		detail += std::format("\n  - {}:{} {} ({})", fileName(record.location.file_name()), record.location.line(),
			record.location.function_name(), record.afterFlush ? "使用後" : "使用前");
	}
	static std::unordered_set<std::string> reported;
	if (!reported.insert(key).second) {
		return;
	}

	logger_->warn("GPUBuffer \"{}\" が同一フレーム内で使用後に書き換えられました。GPU上では先に使用した箇所も最後の値になります。{}",
		name_.empty() ? "(名前なし)" : name_, detail);
#endif
}

void SHEngine::GPUBuffer::ZeroReset() {
	// Flush時に0で内容物をクリアするフラグを立てる
	if (bufferType_ & BufferType::UAV) {
		return;
	}
	nextData_.assign(sizeInBytes_, 0);
}

BufferType operator|(BufferType a, BufferType b) {
	return static_cast<BufferType>(static_cast<uint8_t>(a) | static_cast<uint8_t>(b));
}

BufferType operator|(uint8_t a, BufferType b) {
	return static_cast<BufferType>(a | static_cast<uint8_t>(b));
}

uint8_t operator&(uint8_t a, BufferType b) {
	return (a & static_cast<uint8_t>(b));
}

uint8_t operator~(BufferType a) {
	return ~static_cast<uint8_t>(a);
}
