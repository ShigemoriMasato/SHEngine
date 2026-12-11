#pragma once
#include "TextureData.h"
#include <Core/DXDevice.h>
#include <Core/Command/CommandObject.h>
#include <map>
#include <unordered_map>
#include <memory>

namespace SHEngine {

	/**
	 * @class TextureManager
	 * @brief テクスチャの読み込みと管理を行うクラス
	 *
	 * ファイルからのテクスチャ読み込み、ウィンドウ用テクスチャ、
	 * スワップチェーン用テクスチャの作成をサポート。
	 * GPUへのアップロードと中間リソースの管理も行う。
	 */
	class TextureManager {
	public:

		/// @brief デフォルトコンストラクタ
		TextureManager() = default;
		/// @brief デストラクタ
		~TextureManager();

		/**
		 * @brief テクスチャマネージャーを初期化
		 * @param device DirectX12デバイス
		 * @param CmdListManager コマンドリストマネージャー
		 * @param cmdObj コマンドオブジェクト(渡した後使用不可能になるため気を付けること)
		 */
		void Initialize(DXDevice* device);

		/**
		 * @brief 全てのテクスチャをクリア
		 */
		void AllTextureClear();

		/**
		 * @brief すべてのテクスチャを読み込む
		 */
		void LoadAllTextures();

		/**
		 * @brief ファイルからテクスチャを読み込む
		 * @param filePath Assets/下のパスを指定する
		 * @return テクスチャハンドル
		 */
		int LoadTexture(const std::string& filePath);

		/// @brief 白色の1x1テクスチャのハンドルを取得
		int GetWhite1x1Texture() const { return 0; }

		/// @brief UVCheckerのハンドルを取得
		int GetUVChecker() const { return 1; }

		/// @brief エラーテクスチャのハンドルを取得
		int GetErrorTextureHandle() const { return 2; }

		/**
		 * @brief ウィンドウ用テクスチャを作成
		 * @param width 幅
		 * @param height 高さ
		 * @param clearColor クリアカラー
		 * @return テクスチャハンドル
		 */
		int CreateWindowTexture(uint32_t width, uint32_t height, uint32_t clearColor, Format format = Format::R8G8B8A8_UNORM, bool unordered = false);

		/**
		 * @brief スワップチェーン用テクスチャを作成
		 * @param resource スワップチェーンのリソース
		 * @return テクスチャハンドル
		 */
		int CreateSwapChainTexture(ID3D12Resource* resource, uint32_t clearColor);

		/**
		* @brief 深度テクスチャ(D32_FLOAT、DSV付き)を作成
		* @param width 幅
		* @param height 高さ
		* @return テクスチャハンドル
		*/
		int CreateDepthTexture(uint32_t width, uint32_t height);

		/**
		 * @brief ビットマップテクスチャを作成
		 * @param width 幅
		 * @param height 高さ
		 * @param colorMap カラーマップ（RGBA形式の32ビットカラーの配列）
		 * @return テクスチャハンドル
		 */
		int CreateBitmapTexture(uint32_t width, uint32_t height, DirectX::ScratchImage& scratchImage);

		/**
		 * @brief テクスチャを削除
		 * @param handle テクスチャハンドル
		 */
		void DeleteTexture(int handle);

		/**
		 * @brief テクスチャを削除
		 * @param textureData テクスチャデータへのポインタ
		 */
		void DeleteTexture(TextureData* textureData);

		/**
		 * @brief ファイルからテクスチャを取得（未読込のときerrorテクスチャを返す）
		 * @param filePath Assets/下のパスを指定する
		 * @return テクスチャハンドル
		 */
		TextureData* GetTextureData(std::string filePath) const;

		/**
		 * @brief テクスチャデータを取得
		 * @param handle テクスチャハンドル
		 * @return TextureDataへのポインタ
		 */
		TextureData* GetTextureData(int handle) const;

		/**
		 * @brief RTV付きテクスチャを取得
		 * @param handle テクスチャハンドル
		 * @return RenderTextureへのポインタ。RenderTextureでない場合はnullptr
		 */
		RenderTexture* GetRenderTexture(int handle) const;

		/**
		 * @brief 深度テクスチャを取得
		 * @param handle テクスチャハンドル
		 * @return DepthTextureへのポインタ。DepthTextureでない場合はnullptr
		 */
		DepthTexture* GetDepthTexture(int handle) const;

		/**
		 * @brief 全てのテクスチャを取得する(ハンドル → TextureData)
		 */
		const std::map<int, std::unique_ptr<TextureData>>& GetTextureDataList() const { return textureDataList_; }

		/**
		 * @brief テクスチャリソースを取得
		 * @param handle テクスチャハンドル
		 * @return ID3D12ResourceのComポインタ
		 */
		ID3D12Resource* GetTextureResource(int handle) const {
			return textureDataList_.at(handle)->GetResource();
		}

		/**
		 * @brief 読み込み待ちのテクスチャをGPUへ転送するコマンドを積む
		 */
		void UploadResources(ID3D12GraphicsCommandList* cmdList);

		/**
		 * @brief 転送に使った中間リソースを解放する。転送のコマンドが実行し終わってから呼ぶ
		 */
		void ClearIntermediateResource();

	private:

		/**
		 * @brief テクスチャ数の上限をチェック
		 * @param offset オフセット
		 */
		void CheckMaxCount(int offset);

		/// @brief DirectX12デバイスへのポインタ
		DXDevice* device_ = nullptr;
		/// @brief SRVマネージャーへのポインタ
		SRVManager* srvManager_ = nullptr;

		/// @brief 最大テクスチャ数
		const int maxTextureCount = 1024;

		/// @brief テクスチャデータのマップ（ハンドル → TextureData）
		std::map<int, std::unique_ptr<TextureData>> textureDataList_;

		struct Resource {
			Microsoft::WRL::ComPtr<ID3D12Resource> res;
		};
		/// @brief 中間リソース
		std::vector<Resource> intermediateResources_;
		/// テクスチャのアップロードに使用する素材のリスト（ハンドル、ScratchImageのペア）
		std::vector<std::pair<int, DirectX::ScratchImage>> uploadStandby_;
		/// @brief 読み込んだテクスチャパスのマップ（ファイルパス → ハンドル）
		std::unordered_map<std::string, int> loadedTexturePaths_;

		/// @brief エラーテクスチャハンドル
		int errorTextureHandle_ = -1;

		/// @brief ロガー
		Logger logger_ = nullptr;
	};

}
