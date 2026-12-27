#pragma once
#include <Space/SpaceGame/Gimmick/Gimmick.h>
#include <Space/SpaceGame/Gimmick/RubbleDashGate/RubbleDashMiniature.h>

class AreaTriggerSystem;

/// @brief ミニゲーム「突っ切る」の入口。
///   エリアトリガー "RubbleDash" に入る     : 粒が集まって、ゲームのミニチュアになる (出るとほどける)
///   インタラクトエリア "RubbleDash" で押す : 画面遷移して、ミニゲームのシーンへ移る
///
/// ミニチュアは、インタラクトエリアを動かすと付いていく。戻ってきたときの位置は、押したときのセーブから復元される
class RubbleDashGate : public Gimmick {
public:

	/// @param container バッファの作成先 (非所有)
	RubbleDashGate(SHEngine::BufferContainer* container, AreaTriggerSystem* areaTrigger, ICC* icc);

	const char* GetName() const override { return "RubbleDashGate"; }

	void UpdateParticle([[maybe_unused]] float deltaTime, ICC* icc) override { miniature_.UpdateParticle(icc); }
	void SetCamera(const Camera* camera) override { miniature_.SetCamera(camera); }
	void DrawParticle(DCC* dcc) override { miniature_.Draw(dcc); }
	void DrawImGui() override { miniature_.DrawImGui(); }

	void SaveConfig() override { miniature_.SaveData(); }

private:

	void OnInitialize(const GimmickInitContext& context) override;
	/// @brief ミニゲームへ移る
	void OnInteract(const GimmickUpdateContext& context) override;
	void OnUpdate(const GimmickUpdateContext& context) override;

	AreaTriggerSystem* areaTrigger_ = nullptr;
	SceneTransition* transition_ = nullptr;

	RubbleDashMiniature miniature_;
};
