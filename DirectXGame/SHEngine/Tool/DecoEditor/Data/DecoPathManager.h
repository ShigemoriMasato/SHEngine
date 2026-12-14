#pragma once
#include <Utility/SearchFile.h>
#include <Assets/Texture/TextureManager.h>
#include "DecoDataManager.h"

namespace Decorate {

	/// @brief モデルファイルのフォルダ階層
	struct DecoPath {
		std::string name;
		std::string fullPath;
		std::vector<DecoPath> children;
	};

	/// @brief 配置できるモデルの一覧を表示し、選んだモデルを配置する
	class PathManager {
	public:

		PathManager(SHEngine::TextureManager* textureManager, DataManager* dataManager);

		DecoPath GetDecoPath(const std::string& name);
		
		//BeginとEndは外で行うこと
		void DrawImGui();

		//folder内を再探索してDecoPathを更新する
		void UpdateDecoPath();

	private:

		void Update();

		SHEngine::TextureManager* textureManager_;
		DataManager* dataManager_;

		DecoPath root_;

		std::vector<std::string> currentPath_;

		int folder_ = 0;
		int model_ = 0;
	};
}
