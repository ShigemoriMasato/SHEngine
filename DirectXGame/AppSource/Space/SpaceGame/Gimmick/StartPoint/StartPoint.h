#pragma once
#include "StartWall.h"
#include "StartScenery.h"
#include <Particle/ParticleSystem.h>
#include <Tool/BezierEditor/BezierEditor.h>
#include <Tool/PathProfileEditor/PathProfileEditor.h>
#include <Utility/Vector.h>
#include <memory>
#include <string>
#include <MoveLimit/MoveLimitSystem.h>
#include <AreaTrigger/AreaTriggerSystem.h>
#include <InteractArea/InteractAreaSystem.h>
#include <UI/ParticleImage.h>

/// @brief スタート地点。次のものをまとめる
///   - 壁 (StartWall)         : インタラクトで壊すと道(橋)になる
///   - 橋の周りの演出 (StartScenery) : 線路と汽車、波打ちながら広がる地面。道になっている間だけ動く
///   - タイトル画像            : エリアトリガー "Title" の中で集まる
class StartPoint {
public:

	/// @brief Update が返す、そのフレームに起きた出来事 (カメラシェイクなどに使う)
	using Event = StartWall::Event;

	/// @param cubeParticle 壁を出す ParticleSystem
	/// @param planeParticle タイトル画像を出す ParticleSystem
	/// @param fieldParticle 線路・汽車・地面を出す ParticleSystem。プール全体に波をかけるので、専用のものを渡す
	///                      (isCube = false のビルボード, 大きさ StartScenery::kParticleCount 以上)
	StartPoint(ParticleSystem* cubeParticle, ParticleSystem* planeParticle, ParticleSystem* fieldParticle,
		ICC* icc, BezierEditor* bezierEditor, SHEngine::TextureManager* textureManager,
		PathProfileEditor* pathProfileEditor, SHEngine::BufferContainer* parent,
		MoveLimitSystem* moveLimit, AreaTriggerSystem* areaTrigger, InteractAreaSystem* interactArea);

	void Initialize(SHEngine::TextureManager* textureManager, SHEngine::ModelManager* modelManager);

	/// @brief InteractAreaSystem::Update / AreaTriggerSystem::Update より後に呼ぶ
	/// @param playerPosition プレイヤーのワールド座標
	Event Update(float deltaTime, const Vector3& playerPosition);

	/// @brief 壁を元に戻す
	void ResetWall() { wall_->ResetWall(); }

	/// @brief 調整値を保存する / 読み込む
	///   壁とタイトル画像: Compiled/Binary/StartPoint.bin
	///   橋の周りの演出 : Compiled/Binary/StartScenery.bin
	bool SaveData() const;
	bool LoadData();

	void DrawImGui();

private:

	static inline const std::string kFileName = "StartPoint.bin";

	AreaTriggerSystem* areaTrigger_ = nullptr;

	SHEngine::BufferContainer* container_ = nullptr;

	std::unique_ptr<StartWall> wall_;
	std::unique_ptr<StartScenery> scenery_;

	// ---- タイトル画像 ----
	std::unique_ptr<Particle::Image> titleImage_;
	Particle::Image::Config titleImageConfig_;
	Vector3 titleImagePosition_ = { 0.0f, 0.0f, 0.0f };
	float visibility_ = 0.0f;	// 1: 画像の形 / 0: 霧散して見えない
};
