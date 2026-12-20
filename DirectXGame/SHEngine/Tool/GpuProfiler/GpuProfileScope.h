#pragma once
#include <Core/Command/ICommandContext.h>
#include <string>
#include <vector>

/// @brief このスコープの中で作ったEmitterを、GpuProfilerの同じ区間にまとめる。入れ子にすると "外側/内側" になる
/// @note 区間は作成時に決まる。実行時(Update)を囲んでも効果はない
///
///   StartPoint::StartPoint(...) {
///       GpuProfileScope scope("StartPoint");
///       emitter_ = particleSystem->CreateEmitter(...);	// "StartPoint/<エミッター名>#<ID>" に出る
///   }
class GpuProfileScope {
public:

	explicit GpuProfileScope(const std::string& name) { groups_.push_back(name); }
	~GpuProfileScope() { groups_.pop_back(); }

	GpuProfileScope(const GpuProfileScope&) = delete;
	GpuProfileScope& operator=(const GpuProfileScope&) = delete;

	/// @brief 今の区間の下に name を置いたパス。どのスコープの中でもなければ "未分類" の下になる
	static std::string MakePath(const std::string& name) {
		if (groups_.empty()) {
			return "未分類/" + name;
		}
		std::string path;
		for (const std::string& group : groups_) {
			path += group + "/";
		}
		return path + name;
	}

private:

	static inline std::vector<std::string> groups_;

};

/// @brief スコープの間にコマンドリストへ積んだ処理のGPU時間を計測する。入れ子にできる
/// @note 名前の "/" はGpuProfilerで階層になる。ImGuiを使わない構成では何もしない
class GpuTimeScope {
public:

#ifdef USE_IMGUI
	GpuTimeScope(SHEngine::ICommandContext* context, const std::string& name) : context_(context) {
		context_->BeginTimeStamp(name);
	}
	~GpuTimeScope() { context_->EndTimeStamp(); }
#else
	GpuTimeScope(SHEngine::ICommandContext*, const std::string&) {}
	~GpuTimeScope() {}
#endif

	GpuTimeScope(const GpuTimeScope&) = delete;
	GpuTimeScope& operator=(const GpuTimeScope&) = delete;

private:

#ifdef USE_IMGUI
	SHEngine::ICommandContext* context_ = nullptr;
#endif

};
