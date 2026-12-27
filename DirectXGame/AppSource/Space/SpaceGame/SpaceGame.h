#pragma once
#include <SHEngine.h>
#include <Assets/Audio/Sound.h>
#include <Utility/Vector.h>
#include <vector>

#include <Common/KeyConfig/InputDevice.h>
#include <Common/Player/PlayerModel.h>
#include <Space/SpaceGame/Render/InfiniteGuideGrid.h>
#include <Space/SpaceGame/Common/SpaceInput.h>
#include <Space/SpaceGame/Camera/SpaceCameraController.h>
#include <Space/SpaceGame/Player/SpacePlayer.h>
#include <Space/SpaceGame/Gimmick/Gimmick.h>
#include <MoveLimit/MoveLimitSystem.h>
#include <AreaTrigger/AreaTriggerSystem.h>
#include <InteractArea/InteractAreaSystem.h>
#include <InteractArea/InteractAreaRenderer.h>
#include <Particle/ParticleSystem.h>
#include <Tool/BezierEditor/BezierEditor.h>
#include <Tool/PathProfileEditor/PathProfileEditor.h>
#include <memory>

class KeyManager;
class ImGuiWindowManager;
class SceneTransition;

/// @brief 宇宙空間ゲーム本体。白い球(プレイヤー)を三人称カメラで操作する。
/// KeyManager・ImGuiWindowManagerは所有せず、外部から受け取る。
class SpaceGame {
public:

	/// @brief SpaceGameの生成に必要なもの。すべて非所有
	struct InitElement {
		SHEngine::Engine* engine;
		const KeyManager* keyManager;
		ImGuiWindowManager* imguiManager;
		BezierEditor* bezierEditor;
		PathProfileEditor* pathProfileEditor;
		SHEngine::BufferContainer* bufferContainer;
		SceneTransition* transition;
	};

	/// @param keyManager 入力取得用(非所有, 更新は呼び出し側)
	/// @param imguiManager 調整ウィンドウ登録先(非所有)
	SpaceGame(const InitElement& element);
	~SpaceGame();

	/// @param screenSize 描画先の解像度
	void Initialize(const Vector2& screenSize);

	void Update(float deltaTime);

	void Draw();
	/// @brief パーティクルの描画。Compute の完了待ちと Direct の実行は呼び出し側で行う
	void DrawParticle();
	void DrawImGui();
	/// @brief ゲーム画面(Display)の上に重ねるImGui。Displayの描画の後に呼ぶ
	void DrawViewportImGui();

	const Camera* GetCamera() const { return cameraController_.GetCamera(); }

	/// @brief 現在操作しているデバイス(キーボード／マウス or コントローラー)
	InputDevice GetActiveDevice() const;
	/// @brief 直近フレームの入力
	const SpaceInput& GetInput() const { return inputState_; }

private:

	void SaveConfigs() const;

	/// @brief 進行状況を集めて保存する / 読み込んで反映する
	bool SaveProgress() const;
	bool LoadProgress();
	void DrawSaveDataImGui();

	/// @brief KeyManager・Inputの結果をゲーム用の入力へ変換する
	SpaceInput MakeInput() const;
	/// @brief カメラのヨーを基準に、入力の移動方向をワールドXZへ変換する
	Vector2 ToWorldMove(const Vector2& move) const;

	void UpdateRenderers(float deltaTime);

	/// @brief 移動制限のグループを登録する。グループを増やすときは MoveLimitGroups.h に名前を足してここで登録する
	void RegisterMoveLimitGroups();
	/// @brief エリアトリガーを登録する。増やすときは AreaTriggerNames.h に名前を足してここで登録する
	void RegisterAreaTriggers();

	// ================- 外部(非所有) -================
	SHEngine::Engine* engine_ = nullptr;
	SHEngine::DirectCommandContext* directContext_ = nullptr;
	SHEngine::ComputeCommandContext* computeContext_ = nullptr;
	SHEngine::Input* engineInput_ = nullptr;
	const KeyManager* keyManager_ = nullptr;
	ImGuiWindowManager* imguiManager_ = nullptr;
	BezierEditor* bezierEditor_ = nullptr;
	PathProfileEditor* pathProfileEditor_ = nullptr;
	SceneTransition* transition_ = nullptr;

	// ================- ゲーム -================
	SpacePlayer player_;
	SpaceCameraController cameraController_;
	SpaceInput inputState_{};
	// プレイヤーの移動制限(AABB・円柱)
	MoveLimitSystem moveLimit_;
	// プレイヤーがどのエリアにいるか(演出のきっかけ)
	AreaTriggerSystem areaTrigger_;
	// 中に入ってボタンを押すエリア(判定だけ)
	InteractAreaSystem interactArea_;

	// ================- パーティクル -================
	static constexpr uint32_t kCubeParticleCount = 1024 * 1024;
	static constexpr uint32_t kPlaneParticleCount = 1024 * 256;	// Title.png (800x128) で約10万個使う
	SHEngine::BufferContainer* gameContainer_ = nullptr;
	ParticleSystem cubeParticle_;
	ParticleSystem planeParticle_;	// ビルボードしない板 (画像のパーティクル用)
	ParticleSystem fieldParticle_;	// スタート地点の線路・汽車・地面専用。ビルボードする板 (プール全体が波打つ。StartScenery が ParticleWave をかける)
	// cubeParticle_ / planeParticle_ / fieldParticle_ のエミッターを使うため、それらより後に宣言する(先に破棄される)
	// 増やすときは、SpaceGame のコンストラクタで足す。更新も描画もこの順に行う
	std::vector<std::unique_ptr<Gimmick>> gimmicks_;
	// インタラクトエリアの柱と誘導線。これも cubeParticle_ より後に宣言する
	InteractAreaRenderer interactAreaRenderer_;

	// ================- セーブデータ -================
	bool isInitialized_ = false;	// 再初期化(最初からやり直す)では、セーブを読まない
	bool autoSave_ = true;			// 起動時に読み込み、インタラクトしたときと終了時に保存する
	bool skipSaveOnExit_ = false;	// 削除した直後に終了しても、書き直さないようにする

	// ================- 音 -================
	SHEngine::Sound bgm_;

	// ================- 描画 -================
	PlayerModel playerModel_;

	// 何も無い空間だと移動が分からないため、プレイヤー周辺に目印の格子を無限に続いて見せる(デバッグ用, 保存しない)
	InfiniteGuideGrid guideGrid_;
};
