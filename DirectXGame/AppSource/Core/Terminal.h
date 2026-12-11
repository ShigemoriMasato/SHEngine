#pragma once
#include <SHEngine.h>
#include <Scene/SceneManager.h>

/// @brief アプリケーションの入口。エンジンとシーン管理を持ち、メインループを回す
class Terminal {
public:

	Terminal(HINSTANCE hInstance);
	
	/// @brief 終了要求が来るまでメインループを回す
	void Run();

private:

	bool IsLoop() const;

	std::unique_ptr<SHEngine::Engine> engine_ = nullptr;
	std::unique_ptr<SceneManager> sceneManager_ = nullptr;

};
