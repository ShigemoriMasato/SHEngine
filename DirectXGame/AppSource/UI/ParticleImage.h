#pragma once
#include <Particle/ParticleSystem.h>
#include <Assets/Texture/TextureData.h>
#include <Utility/Vector.h>
#include <Utility/Matrix.h>
#include <cstdint>

class BinaryManager;

namespace Particle {

	/// @brief テクスチャを 1ピクセル = 1粒 で並べ、visibility (0～1) で霧散・出現させる。
	/// 見た目は visibility だけで決まるので、途中で値を戻せばそのまま逆再生になる
	///
	///   image_ = std::make_unique<Particle::Image>(&particleSystem_, textureData, computeContext_);
	///   image_->SetTransform(world);
	///   image_->SetVisibility(t);	// 1: 画像の形 / 0: 霧散して見えない
	///
	/// @note ParticleSystem より先に破棄すること (デストラクタでエミッターを解放する)
	/// @note 粒は画像の全ピクセル分 (透明な部分も含む) 確保する。大きな画像では ParticleSystem の残りに注意
	/// @note 値の変更は、そのフレームの ParticleSystem::Update より前に行うこと
	class Image {
	public:

		/// @brief 見た目の調整値。長さはエミッターのローカル単位
		struct Config {
			float pixelSize = 0.05f;		// 1ピクセルの大きさ。画像の幅 = ピクセル数 * pixelSize
			float scatterDistance = 2.0f;	// 霧散しきるまでに流れる距離
			float flowScale = 1.5f;			// 流れの細かさ。大きいほど細かい渦になる
			float stagger = 0.4f;			// 粒ごとの開始のばらつき (0～0.95)。0 なら全部同時
			float alphaThreshold = 0.5f;	// これ未満のアルファのピクセルは粒を出さない
			float randomness = 0.3f;		// 流れに混ぜる粒ごとのランダムさ。0 なら筋がくっきり残る
			Vector3 drift = { 0.0f, 0.5f, 0.0f };			// 霧散しきったときに全体が流れる量
			Vector4 tint = { 1.0f, 1.0f, 1.0f, 1.0f };		// 画像の色に掛ける色

			/// @brief 調整値を編集する (Begin/End は呼び出し側。複数並べるときは PushID で区別する)
			/// @return 値が変わったか
			bool DrawImGui();
			/// @brief 全ての値を固定順で書き出す。バージョンは持たないので、持ち主の設定のバージョンで管理する
			void Save(BinaryManager& manager) const;
			/// @brief Save と同じ順で読む。途中で失敗したら何も変更しない (失敗は manager.IsFailed() で分かる)
			void Load(BinaryManager& manager);
			/// @brief 非有限の値は既定値へ戻し、範囲外の値は丸める
			void Validate();
		};

		/// @param particleSystem エミッターの作成先 (非所有, Initialize 済みであること)
		/// @param texture 表示する画像 (非所有, GPUへ転送済みであること)
		/// @param icc エミッターの確保に使うコンテキスト
		/// @note 最初は visibility 0 (見えない)
		Image(ParticleSystem* particleSystem, SHEngine::TextureData* texture, ICC* icc);
		~Image();

		Image(const Image&) = delete;
		Image& operator=(const Image&) = delete;

		/// @param visibility 1: 画像の形 / 0: 霧散して見えない。範囲外は丸める
		void SetVisibility(float visibility);
		float GetVisibility() const { return visibility_; }

		/// @brief 画像の中心の行列。画像はローカルの XY 平面にあり、-Z 側から見て正しい向きになる
		void SetTransform(const Matrix4x4& world);

		void SetConfig(const Config& config);
		const Config& GetConfig() const { return config_; }

		/// @brief 調整値と visibility を編集する (Begin/End は呼び出し側)
		void DrawImGui();

		/// @brief 表示する画像を差し替える。見た目はすぐに変わるので、霧散しきっている間に呼ぶと自然に切り替わる
		/// @note 粒の数は最初の画像のピクセル数のまま変わらない。それより大きい画像は渡さないこと
		void ChengeTexture(SHEngine::TextureData* texture);

	private:

		/// @brief Image/Update.CS.hlsl の ImageConfig と同じ並び
		struct GPUConfig {
			uint32_t imageSize[2];
			float visibility;
			float pixelSize;

			float scatterDistance;
			float flowScale;
			float stagger;
			float alphaThreshold;

			Vector3 drift;
			float randomness;

			Vector4 tint;
		};
		static_assert(sizeof(GPUConfig) == 64, "Image/Update.CS.hlsl の ImageConfig と合わせる");

		/// @brief 更新グラフを (保存データが無ければ) 組み立て、引数を Bind する
		void SetupGraph(SHEngine::TextureData* texture);
		void Upload();

		// ParticleSystem が所有する。デストラクタで解放を依頼する
		Emitter* emitter_ = nullptr;
		// エミッターのコンテナが所有する (エミッターと一緒に破棄される)
		SHEngine::GPUBuffer* configBuffer_ = nullptr;

		uint32_t imageSize_[2] = {};
		float visibility_ = 0.0f;
		Config config_{};
	};

}
