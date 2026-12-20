#pragma once
#include <Compute/Graph/ComputeTrigger.h>
#include <Render/Buffer/BufferContainer.h>
#include <Assets/Model/ModelData.h>
#include <Utility/Vector.h>
#include <cstdint>

namespace SHEngine {
	class TextureData;
}

// モデルの表面に、テクスチャの色と密度でパーティクルを配置する (Particle/EmitFunc/SurfaceModel.CS.hlsl)
//
//   テクスチャの RGB : 粒の色
//   テクスチャの A   : 粒の密度 (1 のところは濃く、0 のところには置かない)。粒の透明度にはならない
//
// 粒の rotations には表面の法線 (モデルのローカル空間) を書き込む。
// Mesh/Particle/Surface.MS.hlsl で描くと、粒が法線を向き、カメラから見て裏側の粒は裏面カリングで消える
// 位置はエミッターのローカル空間。オブジェクトの Transform は Emitter::SetParentMatrix で与える
namespace Particle::SurfaceModel {

	/// @brief 配置の設定
	struct Desc {
		/// @brief 色と密度に使うテクスチャ。nullptr ならモデルのマテリアルのテクスチャ
		const SHEngine::TextureData* texture = nullptr;
		/// @brief パーティクルのスケール
		float particleScale = 0.02f;
		/// @brief テクスチャの色にかける色。a は粒の透明度になる
		Vector4 color = { 1.0f, 1.0f, 1.0f, 1.0f };
		/// @brief 密度の差の強さ (密度 = A の densityContrast 乗)。大きいほど濃いところに粒が集まり、0 なら差が無くなる
		float densityContrast = 1.0f;
		/// @brief 密度の抽選に外れたときの引き直し回数の上限。使い切った粒は隠す
		uint32_t maxAttempts = 64;
		/// @brief 乱数の種。0 なら毎回ランダム
		uint32_t seed = 0;
	};

	/// @brief trigger に「モデルの表面にパーティクルを配置する」処理を設定する(実行はしない)
	/// @note 設定するもの: 引数(SurfaceConfig / SurfaceTriangles / AliasProbability / AliasIndex)の Bind、
	///       グラフが空のときの既定のディスパッチ ("Particles" の数)。実行は呼び出し側で行う
	///         - Emitter の Trigger なら emitter->Request(名前) (次の Emitter::Update で1回実行)
	///         - それ以外なら trigger->Fire(context)
	///       同じ trigger で2回目以降に呼んだ場合は、Bind 済みのバッファ(要素数が足りるもの)を使い回し、中身だけ書き換える
	/// @param trigger 実行に使う Trigger (Emitter::CreateTrigger で作ったもの)
	/// @param container 処理で使う GPUBuffer の作成先。処理が実行されるまで生存している必要がある
	/// @param modelData 配置先のモデル。ノードの変換は考慮しない
	/// @return 設定できたか (三角形が無い場合は false)
	bool SetupSurfaceModel(SHEngine::ComputeTrigger* trigger, SHEngine::BufferContainer* container,
		const ModelData* modelData, const Desc& desc);

}
