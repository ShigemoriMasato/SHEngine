#pragma once
#include "IScene.h"

/// @brief 現在のシーンを持ち、Update・Drawの呼び出しとシーンの切り替えを行う
class SceneManager {
public:

	SceneManager() = default;
	~SceneManager() = default;
	void Initialize(SHEngine::Engine* engine);
	void Update();
	void Draw();

	/// @brief アプリケーションの終了命令
	bool IsLoop() const;

private:

	/// @brief WM_SIZEの要求があればスワップチェーンを作り直す。Updateの最初に呼ぶ
	void ResizeSwapChain();

	SHEngine::Engine* engine_ = nullptr;
	
	std::unique_ptr<IScene> currentScene_ = nullptr;
	std::unique_ptr<IScene> nextScene_ = nullptr;
	std::unique_ptr<CommonData> commonData_ = nullptr;

};
