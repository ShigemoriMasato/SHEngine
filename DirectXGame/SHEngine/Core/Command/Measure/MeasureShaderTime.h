#pragma once
#include <Core/DXDevice.h>
#include <string>
#include <vector>

namespace SHEngine {

	class ICommandContext;

	/// @brief 計測が終わった1区間分のGPU処理時間
	struct GPUTimeResult {
		std::string name;
		/// 処理時間(秒)。子の時間も含む
		double seconds = 0.0;
		/// 親の番号(結果一覧の中での位置)。フレーム全体を表す先頭の要素だけ -1
		int parent = -1;
	};

	/// @brief タイムスタンプクエリでGPUの処理時間を計測する
	/// @note GPUの結果は数フレーム遅れて届く。名前と時刻がずれないよう、計測の記録もフレームごとに保存しておく
	class MeasureShaderTime {
	public:

		void Initialize(DXDevice* device, ID3D12CommandQueue* queue);

		/// @brief 前回の計測結果を取り出し、このフレームの計測を始める
		void NewFrame(SHEngine::ICommandContext* commandContext);

		/// @brief このフレームの計測を終え、結果をリードバックバッファへコピーするコマンドを積む
		void FinFrame(SHEngine::ICommandContext* commandContext);

		void Begin(SHEngine::ICommandContext* commandContext, const std::string& name);

		void End(SHEngine::ICommandContext* commandContext);

		/// @brief 名前が一致する最初の計測結果(秒)。なければ0
		double GetTimeStampResult(const std::string& name) const;

		/// @brief 最後に届いた1フレーム分の計測結果。親は必ず子より前に並ぶ
		const std::vector<GPUTimeResult>& GetResults() const { return results_; }

	private:

		// 1フレームで計測できる区間の数。1区間につき開始と終了で2つのクエリを使う
		static constexpr int kMaxRecordCount = 512;
		static constexpr int kQueryCount = kMaxRecordCount * 2;
		// 上限を超えて記録できなかった区間
		static constexpr int kInvalidRecord = -1;

		struct Record {
			std::string name;
			int parent = -1;
		};

		// フレームバッファ1つ分の計測。クエリの番号は、記録の番号 * 2 が開始、+ 1 が終了
		struct Frame {
			Microsoft::WRL::ComPtr<ID3D12QueryHeap> queryHeap;
			Microsoft::WRL::ComPtr<ID3D12Resource> readBackBuffer;
			const uint64_t* mapped = nullptr;
			std::vector<Record> records;
			// リードバックバッファへのコピーを積み終えているか
			bool isResolved = false;
		};

		void PutTimeStamp(ICommandContext* commandContext, int queryIndex);

		/// @brief GPUから届いた時刻を、同じフレームの記録と組み合わせて結果にする
		void ReadResults(const Frame& frame);

		std::vector<Frame> frames_;
		// 計測中の区間(外側から順)の記録の番号
		std::vector<int> openRecords_;

		std::vector<GPUTimeResult> results_;

		uint64_t frequency_ = 0;
		bool isOverflowLogged_ = false;

		Logger logger_;

	};

}
