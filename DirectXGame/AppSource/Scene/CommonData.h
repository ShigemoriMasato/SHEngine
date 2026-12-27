#pragma once
#include <Render/Screen/WindowsAPI.h>
#include <Render/Screen/SwapChain.h>
#include <Render/Screen/Display.h>
#include <Common/KeyConfig/KeyManager.h>
#include "Transition/SceneTransition.h"

/// @brief シーンをまたいで共有するデータ。SceneManagerが所有する
struct CommonData {
	std::unique_ptr<SHEngine::Screen::SwapChain> window;	// メインウィンドウとスワップチェーンのセット
	std::unique_ptr<SHEngine::Screen::Display> display = nullptr;	// メインディスプレイ
	std::unique_ptr<SHEngine::Screen::Display> subDisplay = nullptr;	// サブディスプレイ

	std::unique_ptr<KeyManager> keyManager = nullptr;	// キーマネージャーの共通データ

	SceneTransition transition;	// 画面遷移。シーンをまたいで続く

	bool shutDown_ = false;	// システム終了フラグ
};
