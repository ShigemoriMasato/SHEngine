#pragma once
#include <Compute/Graph/ComputeTrigger.h>
#include <Render/Buffer/BufferContainer.h>
#include <Utility/Vector.h>
#include <cstdint>

// XZ 平面の長方形の範囲に、パーティクルを格子状に敷き詰める (Particle/EmitFunc/Field.CS.hlsl)
//
// パーティクルの並び: [格子の粒 (X が先に進む) ...][余り(scale 0 で隠す)]
// 位置はエミッターのローカル空間。オブジェクトの Transform は Emitter::SetParentMatrix で与える
namespace Particle::FieldEmit {

	/// @brief 敷き詰める範囲と粒の設定
	struct Desc {
		/// @brief 範囲の中心。y が敷き詰める高さ
		Vector3 center = { 0.0f, 0.0f, 0.0f };
		/// @brief 範囲の半分の大きさ (x: X方向, y: Z方向)
		Vector2 halfSize = { 10.0f, 10.0f };
		/// @brief 粒の間隔 [m]
		float spacing = 0.5f;
		/// @brief XZ のばらつき (間隔に対する割合。0 なら整列、1 なら隣の格子まで)
		float jitter = 0.0f;
		/// @brief 高さのばらつき [m] (±)
		float heightJitter = 0.0f;
		/// @brief パーティクルのスケール
		float particleScale = 0.1f;
		/// @brief パーティクルの色
		Vector4 color = { 1.0f, 1.0f, 1.0f, 1.0f };
		/// @brief 乱数の種。0 なら毎回ランダム
		uint32_t seed = 0;
	};

	/// @brief 設定した結果(表示・デバッグ用)
	struct Info {
		uint32_t capacity = 0;		// 使えるパーティクル数 (trigger の数 "Particles")
		uint32_t countX = 0;		// X方向の粒の数
		uint32_t countZ = 0;		// Z方向の粒の数
		uint32_t placedCount = 0;	// 実際に配置する粒の数
		bool truncated = false;		// capacity が足りず、奥の列を削ったか
	};

	/// @brief 格子の数 (countX * countZ) を求める。capacity とは関係なく範囲と間隔だけで決まる
	void CalculateGridCount(const Desc& desc, uint32_t& countX, uint32_t& countZ);

	/// @brief trigger に「XZ 平面に格子状にパーティクルを配置する」処理を設定する(実行はしない)
	/// @note 設定するもの: 引数 FieldEmitConfig の Bind、グラフが空のときの既定のディスパッチ ("Particles" の数)。
	///       実行は呼び出し側で行う
	///         - Emitter の Trigger なら emitter->Request(名前) (次の Emitter::Update で1回実行)
	///         - それ以外なら trigger->Fire(context)
	///       同じ trigger で2回目以降に呼んだ場合は、Bind 済みのバッファを使い回し、中身だけ書き換える
	/// @param trigger 実行に使う Trigger。数 "Particles" と、パーティクルのバッファ(b0 / t0 / u0~u3)の既定が設定済みであること
	///                (Emitter::CreateTrigger で作ったものなら設定済み)
	/// @param container 処理で使うGPUBufferの作成先。処理が実行されるまで生存している必要がある
	/// @return 設定できたか (trigger に数 "Particles" が無ければ false)
	bool SetupFieldEmit(SHEngine::ComputeTrigger* trigger, SHEngine::BufferContainer* container,
		const Desc& desc, Info* info = nullptr);

}
