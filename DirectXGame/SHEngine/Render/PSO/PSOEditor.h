#pragma once
#include <Render/PSO/PSOManager.h>

namespace SHEngine::PSO {

	/**
	 * @class Editor
	 * @brief パイプラインステートオブジェクト（PSO）を編集・設定するクラス
	 *
	 * 現在設定されているPSOを変更し、PSOマネージャーを通して
	 * パイプラインステートをコマンドリストに設定する。
	 */
	class Editor {
	public:

		/**
		 * @brief コンストラクタ
		 * @param device DirectX12デバイス
		 */
		Editor();
		/// @brief デストラクタ
		~Editor() = default;

		/**
		 * @brief PSOエディタを初期化
		 * @param device DirectX12デバイス
		 */
		void Initialize(DXDevice* device, ShelfManager* shelfManager);

		/**
		 * @brief フレーム開始時の初期化
		 * @param commandList コマンドリスト
		 */
		void FrameInitialize();

		/**
		 * @brief 設定した内容でPSOを設定し、内部の設定をデフォルトに戻す
		 *
		 * デフォルト設定はEngine/PSO/PSOConfigに定義されている。
		 * @param commandList コマンドリスト
		 * @param config PSO設定
		 * @return 設定が成功した場合はtrue、失敗した場合はfalse
		 */
		[[nodiscard]]
		bool SetPSO(ID3D12GraphicsCommandList* commandList, const PSO::Config& config);

		/// @brief シェーダーと、それを使うPSOを破棄する。次に使うときに再コンパイルされる
		/// @param shaderName "All"なら全シェーダー
		void ResetShader(const std::string& shaderName = "All");

	private:

		/// @brief PSOマネージャー
		std::unique_ptr<Manager> psoManager_;

		/// @brief 現在のPSO設定
		PSO::Config nowConfig_{};

		bool frameFirst_ = true;

		/// @brief ログ出力用logger
		std::shared_ptr<spdlog::logger> logger_;

		/// @brief 初回フラグ
		bool isFirst_ = true;

		std::vector<D3D_PRIMITIVE_TOPOLOGY> topologyList_ = {
			D3D10_PRIMITIVE_TOPOLOGY_TRIANGLELIST,
			D3D10_PRIMITIVE_TOPOLOGY_LINELIST,
			D3D10_PRIMITIVE_TOPOLOGY_POINTLIST,
		};

	};

}
