#pragma once
#include <AreaTrigger/AreaTriggerSystem.h>
#include <Space/SpaceGame/Gimmick/Gimmick.h>
#include <Space/SpaceGame/Gimmick/WhaleShow/Sea/Sea.h>
#include <Space/SpaceGame/Gimmick/WhaleShow/Whale/Whale.h>
#include <Tool/SoundCueEditor/SoundCueEditor.h>
#include <Tool/SoundCueEditor/SoundCuePlayer.h>

/// @brief クジラの演出。海・クジラ・始めるきっかけをまとめる。
///   エリアトリガー "Whale" に入る   : 海が広がる (出ると消える)
///   インタラクトエリア "Whale" で押す : クジラが現れ、アニメーションを1回再生して潜っていく。
///                                      再生中はエリアが枯れ、もう一度押すとクジラが消える (飛沫は残る)
///
/// 行列の親子関係: クジラ → 海 → インタラクトエリア "Whale"。エリアを動かすと、全部が付いていく
///
/// 音: クジラのアニメーションの時刻に合わせて、SoundCueEditor で置いた音を鳴らす
///   (Compiled/Binary/SoundCueEditor/Gimmick/Whale.bin)
///
/// 進行状況は保存しない。再生中に終了しても、次は待機中から始まる
class WhaleShow : public Gimmick {
public:

	/// @param container バッファの作成先 (非所有)
	WhaleShow(SHEngine::BufferContainer* container, AreaTriggerSystem* areaTrigger);

	const char* GetName() const override { return "WhaleShow"; }

	/// @brief 波と粒の計算を Compute へ積む
	void UpdateParticle(float deltaTime, ICC* icc) override { sea_.UpdateParticle(deltaTime, icc); }

	void SetCamera(const Camera* camera) override { sea_.SetCamera(camera); }
	void DrawParticle(DCC* dcc) override { sea_.DrawParticle(dcc); }
	/// @brief クジラの描画。透けるので、不透明なものより後に呼ぶ
	void Draw(DCC* dcc, const Camera* camera) override;

	/// @brief 調整値を保存する (Compiled/Binary/ の Sea.bin と Whale.bin、音のキュー)
	void SaveConfig() override;

	void DrawImGui() override;

private:

	void OnInitialize(const GimmickInitContext& context) override;
	/// @brief クジラを出す
	void OnInteract(const GimmickUpdateContext& context) override;
	/// @brief 再生中のクジラを消す
	void OnReset(const GimmickUpdateContext& context) override;
	void OnUpdate(const GimmickUpdateContext& context) override;
	bool OnLoadState(BinaryManager& file) override;

	static inline const std::string kSoundCategory = "Gimmick";
	static inline const std::string kSoundItem = "Whale";

	/// @brief クジラを最初から出し、音も最初に戻す
	void StartWhale();
	/// @brief クジラの時刻に合わせて音を鳴らす。Whale::Update の後に呼ぶ
	void UpdateSound(float deltaTime);

	AreaTriggerSystem* areaTrigger_ = nullptr;

	Sea sea_;
	Whale whale_;

	SoundCueEditor soundEditor_{ kSoundCategory };
	SoundCuePlayer soundPlayer_;
};
