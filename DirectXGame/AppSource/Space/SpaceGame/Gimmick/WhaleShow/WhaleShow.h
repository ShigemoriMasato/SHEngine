#pragma once
#include <AreaTrigger/AreaTriggerSystem.h>
#include <InteractArea/InteractAreaSystem.h>
#include <Space/SpaceGame/Gimmick/Sea/Sea.h>
#include <Space/SpaceGame/Gimmick/Whale/Whale.h>

namespace SHEngine {
	class ModelManager;
}

/// @brief クジラの演出。海・クジラ・始めるきっかけをまとめる。
///   エリアトリガー "Whale" に入る   : 海が広がる (出ると消える)
///   インタラクトエリア "Whale" で押す : クジラが現れ、アニメーションを1回再生して潜っていく。
///                                      再生中はエリアが枯れ、もう一度押すとクジラが消える (飛沫は残る)
///
/// 行列の親子関係: クジラ → 海 → インタラクトエリア "Whale"。エリアを動かすと、全部が付いていく
class WhaleShow {
public:

	/// @brief このフレームに起きたこと。カメラの揺れなど、外の演出に使う
	using Event = Whale::Event;

	/// @param container バッファの作成先 (非所有)
	WhaleShow(SHEngine::BufferContainer* container, AreaTriggerSystem* areaTrigger, InteractAreaSystem* interactArea);

	void Initialize(SHEngine::ModelManager* modelManager);

	/// @brief AreaTriggerSystem::Update と InteractAreaSystem::Update より後に呼ぶ
	Event Update(float deltaTime);
	/// @brief 波と粒の計算を Compute へ積む
	void UpdateParticle(float deltaTime, ICC* icc) { sea_.UpdateParticle(deltaTime, icc); }

	void SetCamera(const Camera* camera) { sea_.SetCamera(camera); }
	void DrawParticle(DCC* dcc) { sea_.DrawParticle(dcc); }
	/// @brief クジラの描画。透けるので、不透明なものより後に呼ぶ
	void Draw(DCC* dcc, const Camera* camera);

	/// @brief 調整値を保存する (Compiled/Binary/ の Sea.bin と Whale.bin)
	void SaveData() const;

	void DrawImGui();

private:

	AreaTriggerSystem* areaTrigger_ = nullptr;
	InteractAreaSystem* interactArea_ = nullptr;

	Sea sea_;
	Whale whale_;
};
