#pragma once
#include <Core/Command/ICommandContext.h>
#include <array>
#include <map>
#include <string>
#include <vector>

/// @brief GPUの処理時間を、計測名の "/" 区切りの階層ごとに合計してImGuiで表示する
/// @note 計測は GpuTimeScope、区間の指定は GpuProfileScope で行う
class GpuProfiler {
public:

	/// @brief 届いている計測結果を取り込む。画面を閉じている間の最大値も残すため、毎フレーム1回呼ぶ
	void Collect(const SHEngine::ICommandContext* compute, const SHEngine::ICommandContext* direct);

	/// @brief 中身だけを描画する(Begin/Endは呼び出し側)。USE_IMGUIが無効なら何もしない
	void DrawImGui();

	/// @brief これまでの計測結果をすべて消す
	void Reset();

private:

	enum Queue { kCompute, kDraw, kQueueCount };

	// 時間の単位はすべてミリ秒
	struct Node {
		std::map<std::string, Node> children;
		// このフレームの時間
		std::array<double, kQueueCount> current{};
		// このフレームに、この項目自身が計測されたか。されていなければ子の合計を使う
		std::array<bool, kQueueCount> isMeasured{};
		// 移動平均
		std::array<double, kQueueCount> average{};
		// Compute + 描画 の最大
		double peak = 0.0;

		double GetAverageTotal() const { return average[kCompute] + average[kDraw]; }
	};

	void AddResults(const std::vector<SHEngine::GPUTimeResult>& results, Queue queue);
	/// @brief "/" 区切りの名前に対応する項目。なければ作る
	Node& FindOrCreate(const std::string& path);

	static void BeginNode(Node& node);
	/// @brief 子から順に合計し、平均と最大を更新する
	static void FinishNode(Node& node);

	void DrawNode(const std::string& name, const Node& node, double total) const;

	Node root_;
	// フレーム全体(ComputeとDirectが互いを待つ時間も含む)の移動平均
	std::array<double, kQueueCount> frameAverage_{};

	// 重い順に並べるか。falseなら名前順
	bool sortByTime_ = false;

};
