#pragma once
#include "StartWall.h"
#include "StartScenery.h"
#include <Space/SpaceGame/Gimmick/Gimmick.h>
#include <Assets/Audio/Sound.h>
#include <Particle/ParticleSystem.h>
#include <Tool/BezierEditor/BezierEditor.h>
#include <Tool/PathProfileEditor/PathProfileEditor.h>
#include <Utility/Vector.h>
#include <memory>
#include <string>
#include <MoveLimit/MoveLimitSystem.h>
#include <AreaTrigger/AreaTriggerSystem.h>
#include <UI/ParticleImage.h>
#include <Space/SpaceGame/Gimmick/Message/TutorialMessage.h>
#include <Space/SpaceGame/Gimmick/Message/InteractMessage.h>

/// @brief スタート地点。次のものをまとめる
///   - 壁 (StartWall)         : インタラクトで壊すと道(橋)になる
///   - 橋の周りの演出 (StartScenery) : 線路と汽車、波打ちながら広がる地面。道になっている間だけ動く
///   - タイトル画像            : エリアトリガー "Title" の中で集まる
///   - 操作説明 (TutorialMessage) : エリアトリガー "Tutorial" の中で集まる。画像はデバイスに合わせて切り替わる
///   - ボタンの案内 (InteractMessage) : インタラクトエリアの中でしばらくインタラクトしないと、床面に集まる
/// インタラクトエリア "Wall" で押すと壁を叩き、道になった後にもう一度押すと壁に戻る
class StartPoint : public Gimmick {
public:

	/// @param cubeParticle 壁を出す ParticleSystem
	/// @param planeParticle タイトル画像と操作説明、ボタンの案内を出す ParticleSystem
	/// @param fieldParticle 線路・汽車・地面を出す ParticleSystem。プール全体に波をかけるので、専用のものを渡す
	///                      (isCube = false のビルボード, 大きさ StartScenery::kParticleCount 以上)
	StartPoint(ParticleSystem* cubeParticle, ParticleSystem* planeParticle, ParticleSystem* fieldParticle,
		ICC* icc, BezierEditor* bezierEditor, SHEngine::TextureManager* textureManager,
		PathProfileEditor* pathProfileEditor, SHEngine::BufferContainer* parent,
		MoveLimitSystem* moveLimit, AreaTriggerSystem* areaTrigger);

	const char* GetName() const override { return "StartPoint"; }

	/// @brief 調整値を保存する
	///   壁とタイトル画像、操作説明、ボタンの案内: Compiled/Binary/StartPoint.bin
	///   橋の周りの演出 : Compiled/Binary/StartScenery.bin
	void SaveConfig() override;

	void DrawImGui() override;

private:

	void OnInitialize(const GimmickInitContext& context) override;
	/// @brief 壁を叩く
	void OnInteract(const GimmickUpdateContext& context) override;
	/// @brief 道を壁に戻す
	void OnReset(const GimmickUpdateContext& context) override;
	void OnUpdate(const GimmickUpdateContext& context) override;
	void OnSaveState(BinaryManager& file) const override;
	bool OnLoadState(BinaryManager& file) override;

	/// @brief 調整値を読み込む
	bool LoadConfig();

	static inline const std::string kFileName = "StartPoint.bin";

	AreaTriggerSystem* areaTrigger_ = nullptr;

	SHEngine::BufferContainer* container_ = nullptr;

	std::unique_ptr<StartWall> wall_;
	std::unique_ptr<StartScenery> scenery_;
	SHEngine::Sound breakSound_;

	std::unique_ptr<TutorialMessage> tutorialMessage_;
	std::unique_ptr<InteractMessage> interactMessage_;

	// ---- タイトル画像 ----
	std::unique_ptr<Particle::Image> titleImage_;
	Particle::Image::Config titleImageConfig_;
	Vector3 titleImagePosition_ = { 0.0f, 0.0f, 0.0f };
	float visibility_ = 0.0f;	// 1: 画像の形 / 0: 霧散して見えない
};
