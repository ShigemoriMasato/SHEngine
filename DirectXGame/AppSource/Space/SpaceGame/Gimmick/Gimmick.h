#pragma once
#include <SHEngine.h>
#include <InteractArea/InteractAreaHandle.h>
#include <Utility/Vector.h>
#include <Common/KeyConfig/InputDevice.h>

class BinaryManager;
class Camera;
class SceneTransition;
class SpaceCameraController;

namespace SHEngine {
	class TextureManager;
	class ModelManager;
}

/// @brief Gimmick の初期化に必要なもの。すべて非所有
struct GimmickInitContext {
	SHEngine::TextureManager* textureManager = nullptr;
	SHEngine::ModelManager* modelManager = nullptr;
	InteractAreaSystem* interactArea = nullptr;
	SceneTransition* transition = nullptr;	// 別のシーンへ移るときに使う
};

/// @brief Gimmick の1フレーム分の更新に必要なもの
struct GimmickUpdateContext {
	float deltaTime = 0.0f;
	Vector3 playerPosition = {};
	SpaceCameraController& camera;	// カメラを揺らすときに使う
	InputDevice device = InputDevice::KeyboardMouse;	// 今使っているデバイス
};

/// @brief ステージに置く仕掛けの基底クラス。SpaceGame は一覧にして順に呼ぶだけで、中身は知らない。
///   押された       : Active なら OnInteract、WaitInitialize (枯れた状態) なら OnReset
///   毎フレーム     : その後に OnUpdate
///   保存するもの   : 調整値 (SaveConfig) と、進行状況 (SaveState / LoadState) を分けて持つ
/// どちらの状態にするかは、派生クラスが area_ で決める
class Gimmick {
public:

	Gimmick() = default;
	virtual ~Gimmick() = default;
	Gimmick(const Gimmick&) = delete;
	Gimmick& operator=(const Gimmick&) = delete;

	/// @brief 名前。セーブデータのキーにも使うので、変えると前のセーブの進行状況は読まれなくなる
	virtual const char* GetName() const = 0;

	/// @brief 最初の状態にする。再初期化でも呼ばれる
	void Initialize(const GimmickInitContext& context);
	/// @brief AreaTriggerSystem::Update と InteractAreaSystem::Update より後に呼ぶ
	/// @return このフレームにインタラクトされたか
	bool Update(const GimmickUpdateContext& context);

	// ================- 描画。自分で描くものがあるときだけ上書きする -================
	/// @brief 粒の計算を Compute へ積む
	virtual void UpdateParticle([[maybe_unused]] float deltaTime, [[maybe_unused]] ICC* icc) {}
	virtual void SetCamera([[maybe_unused]] const Camera* camera) {}
	virtual void DrawParticle([[maybe_unused]] DCC* dcc) {}
	/// @brief 不透明なものより後に呼ばれる
	virtual void Draw([[maybe_unused]] DCC* dcc, [[maybe_unused]] const Camera* camera) {}
	virtual void DrawImGui() {}

	// ================- 保存 -================
	/// @brief 調整値を保存する
	virtual void SaveConfig() {}

	/// @brief 進行状況を書き込む
	void SaveState(BinaryManager& file) const;
	/// @brief 進行状況を読み込んで反映する。Initialize より後に呼ぶ
	/// @return 読めなければ false (今の状態のまま)
	bool LoadState(BinaryManager& file);

	/// @brief 一度でもインタラクトされたことがあるか
	bool WasEverInteracted() const { return everInteracted_; }

protected:

	/// @brief ここで area_ を登録する
	virtual void OnInitialize(const GimmickInitContext& context) = 0;
	/// @brief 通常の状態でインタラクトされた
	virtual void OnInteract([[maybe_unused]] const GimmickUpdateContext& context) {}
	/// @brief 枯れた状態でインタラクトされた。最初の状態に戻す
	virtual void OnReset([[maybe_unused]] const GimmickUpdateContext& context) {}
	virtual void OnUpdate(const GimmickUpdateContext& context) = 0;

	/// @brief 固有の進行状況。他から計算できるものは保存しない
	virtual void OnSaveState([[maybe_unused]] BinaryManager& file) const {}
	/// @brief 読み込んで反映する。読めなければ、何も変えずに false を返す
	virtual bool OnLoadState([[maybe_unused]] BinaryManager& file) { return true; }

	InteractAreaHandle area_;

private:

	bool everInteracted_ = false;
};
