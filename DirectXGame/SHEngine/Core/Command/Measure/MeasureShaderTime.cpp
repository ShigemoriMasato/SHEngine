#include "MeasureShaderTime.h"
#include <Utility/DirectUtilFuncs.h>
#include <Core/Command/ICommandContext.h>

void SHEngine::MeasureShaderTime::Initialize(DXDevice* device, ID3D12CommandQueue* queue) {
	logger_ = GetLogger("Engine");

	frames_.resize(device->GetBufferCount());
	for (Frame& frame : frames_) {
		D3D12_QUERY_HEAP_DESC desc{};
		desc.Type = D3D12_QUERY_HEAP_TYPE_TIMESTAMP;
		desc.Count = kQueryCount;
		device->GetDevice()->CreateQueryHeap(&desc, IID_PPV_ARGS(&frame.queryHeap));

		frame.readBackBuffer.Attach(Func::CreateReadBackResource(device->GetDevice(), sizeof(uint64_t) * kQueryCount));

		void* mapped = nullptr;
		frame.readBackBuffer->Map(0, nullptr, &mapped);
		frame.mapped = static_cast<const uint64_t*>(mapped);
	}

	queue->GetTimestampFrequency(&frequency_);
}

void SHEngine::MeasureShaderTime::NewFrame(ICommandContext* commandContext) {
	Frame& frame = frames_[commandContext->GetCurrentID()];

	ReadResults(frame);

	frame.records.clear();
	frame.isResolved = false;
	openRecords_.clear();

	Begin(commandContext, "Default-GPUTime");
}

void SHEngine::MeasureShaderTime::FinFrame(ICommandContext* commandContext) {
	// この時点で開いているのは、NewFrameで始めたフレーム全体の計測だけのはず
	if (openRecords_.size() != 1) {
		logger_->error("MeasureShaderTime: BeginとEndの数が合っていません。(閉じていない計測: {})", openRecords_.size());
		assert(false && "MeasureShaderTime: BeginとEndの数が合っていません。");
	}
	while (!openRecords_.empty()) {
		End(commandContext);
	}

	Frame& frame = frames_[commandContext->GetCurrentID()];
	if (frame.records.empty()) {
		return;
	}

	// クエリヒープからリードバックバッファにタイムスタンプの結果をコピー
	commandContext->GetCommandList()->ResolveQueryData(frame.queryHeap.Get(), D3D12_QUERY_TYPE_TIMESTAMP,
		0, UINT(frame.records.size() * 2), frame.readBackBuffer.Get(), 0);
	frame.isResolved = true;
}

void SHEngine::MeasureShaderTime::Begin(ICommandContext* commandContext, const std::string& name) {
	Frame& frame = frames_[commandContext->GetCurrentID()];

	if (frame.records.size() >= size_t(kMaxRecordCount)) {
		if (!isOverflowLogged_) {
			logger_->warn("MeasureShaderTime: 1フレームに計測できる数({})を超えました。超えた分は計測されません。", kMaxRecordCount);
			isOverflowLogged_ = true;
		}
		// Endとの対応を崩さないよう、記録できなくても積んでおく
		openRecords_.push_back(kInvalidRecord);
		return;
	}

	const int index = int(frame.records.size());
	frame.records.push_back({ name, openRecords_.empty() ? -1 : openRecords_.back() });
	openRecords_.push_back(index);

	PutTimeStamp(commandContext, index * 2);
}

void SHEngine::MeasureShaderTime::End(ICommandContext* commandContext) {
	if (openRecords_.empty()) {
		logger_->error("MeasureShaderTime::Endが呼ばれましたが、Beginが呼ばれていません。");
		assert(false && "MeasureShaderTime::Endが呼ばれましたが、Beginが呼ばれていません。");
		return;
	}

	const int index = openRecords_.back();
	openRecords_.pop_back();
	if (index != kInvalidRecord) {
		PutTimeStamp(commandContext, index * 2 + 1);
	}
}

double SHEngine::MeasureShaderTime::GetTimeStampResult(const std::string& name) const {
	for (const GPUTimeResult& result : results_) {
		if (result.name == name) {
			return result.seconds;
		}
	}
	return 0.0;
}

void SHEngine::MeasureShaderTime::PutTimeStamp(ICommandContext* commandContext, int queryIndex) {
	const Frame& frame = frames_[commandContext->GetCurrentID()];
	commandContext->GetCommandList()->EndQuery(frame.queryHeap.Get(), D3D12_QUERY_TYPE_TIMESTAMP, UINT(queryIndex));
}

void SHEngine::MeasureShaderTime::ReadResults(const Frame& frame) {
	results_.clear();
	if (!frame.isResolved || frequency_ == 0) {
		return;
	}

	results_.reserve(frame.records.size());
	for (size_t i = 0; i < frame.records.size(); ++i) {
		const uint64_t start = frame.mapped[i * 2];
		const uint64_t end = frame.mapped[i * 2 + 1];
		// 符号なしなので、逆転していた場合に巨大な値にならないようにする
		const double seconds = end > start ? double(end - start) / double(frequency_) : 0.0;
		results_.push_back({ frame.records[i].name, seconds, frame.records[i].parent });
	}
}
