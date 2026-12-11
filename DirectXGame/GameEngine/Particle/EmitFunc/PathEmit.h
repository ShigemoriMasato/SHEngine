#pragma once
#include <Compute/Graph/ComputeTrigger.h>
#include <Render/Buffer/BufferContainer.h>
#include <Tool/BezierEditor/Data/BezierFrameLUT.h>
#include <Tool/PathProfileEditor/Data/PathProfile.h>
#include <cstdint>

namespace SHEngine {
	class TextureManager;
	class ModelManager;
}

// 曲線(BezierFrameLUT)に沿って、部品構成(PathProfile)の形にパーティクルを配置する
//   連続: マスクテクスチャの断面を押し出す       (Particle/EmitFunc/Path/Continuous.CS.hlsl)
//   周期: モデルを一定間隔で並べ、内部に配置する (Particle/EmitFunc/Path/Periodic.CS.hlsl)
//
// パーティクルの並び: [連続の部品 ...][周期の部品 ...][余り(scale 0 で隠す)]
// 位置はエミッターのローカル空間。オブジェクトの Transform は Emitter::SetParentMatrix で与える
namespace Particle::PathEmit {

	/// @brief パスに沿って粒を並べるときの設定
	struct Desc {
		/// @brief パーティクルのスケール
		float particleScale = 0.01f;
		/// @brief 連続: マスクの外を引いたときの引き直し回数の上限(超えたものは隠す)
		uint32_t maxAttempts = 32;
		/// @brief 乱数の種。0 なら毎回ランダム
		uint32_t seed = 0;
	};

	/// @brief 設定した結果(表示・デバッグ用)
	struct Info {
		uint32_t capacity = 0;					// 使えるパーティクル数 (trigger の数 "Particles")
		uint32_t requiredCount = 0;				// 部品構成が必要とするパーティクル数
		uint32_t continuousCount = 0;			// 実際に配置する連続のパーティクル数
		uint32_t periodicCount = 0;				// 実際に配置する周期のパーティクル数
		bool truncated = false;					// capacity が足りず、後ろの部品を削ったか
		uint32_t skippedPartCount = 0;			// テクスチャ/モデルが見つからなかった部品の数(連続はマスクなしで配置、周期は配置しない)
	};

	/// @brief trigger に「曲線に沿って部品構成の形にパーティクルを配置する」処理を設定する(実行はしない)
	/// @note 設定するもの: 引数(PathEmitConfig / PathFrames / PathParts / PathSamples)の Bind、
	///       数 "PathContinuous" / "PathPeriodic"、グラフが空のときの既定のディスパッチ(連続 → 周期 の2つ)。
	///       実行は呼び出し側で行う
	///         - Emitter の Trigger なら emitter->Request(名前) (次の Emitter::Update で1回実行)
	///         - それ以外なら trigger->Fire(context)
	///       曲線・部品構成を編集した後は、もう一度呼んでから実行し直す。
	///       同じ trigger で2回目以降に呼んだ場合は、Bind 済みのバッファ(要素数が足りるもの)を使い回し、中身だけ書き換える
	/// @param trigger 実行に使う Trigger。数 "Particles" と、パーティクルのバッファ(b0 / t0 / u0~u3)の既定が設定済みであること
	///                (Emitter::CreateTrigger で作ったものなら設定済み)
	/// @param container 処理で使うGPUBufferの作成先。処理が実行されるまで生存している必要がある
	/// @param lut 曲線。空なら何もしない
	/// @param profile 部品構成
	/// @param textureManager 連続の部品のマスクテクスチャを探す(読み込み済みのもののみ)。nullptr ならマスクなし
	/// @param modelManager 周期の部品のモデルを読み込む。nullptr なら周期の部品は配置しない
	/// @return 設定できたか
	bool SetupPathEmit(SHEngine::ComputeTrigger* trigger, SHEngine::BufferContainer* container,
		const BezierFrameLUT& lut, const PathProfile& profile,
		SHEngine::TextureManager* textureManager, SHEngine::ModelManager* modelManager,
		const Desc& desc = {}, Info* info = nullptr);

}
