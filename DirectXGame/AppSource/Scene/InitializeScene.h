#pragma once
#include "IScene.h"

/// @brief 起動直後のシーン。キー設定などの初期設定を行い、最初のシーンへ切り替える
class InitializeScene final : public IScene {
public:

	InitializeScene() = default;
	~InitializeScene() = default;
	void Initialize() override;
	std::unique_ptr<IScene> Update() override;
	void Draw() override;

private:



};
