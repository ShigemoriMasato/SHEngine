#pragma once
#include <Render/InstancedModelRenderer.h>
#include <Utility/Vector.h>
#include <memory>
#include <vector>

namespace SHEngine {
	class ModelManager;
}

struct PlayerPose;

/// @brief プレイヤーの見た目。全ゲームで共通に使う。
/// 動きはゲームごとの Player が持ち、毎フレーム PlayerPose で今の状態を受け取って描く。
/// 状態は「意味」だけを受け取り、どう見せるか(色や揺れ)はここで決める
class PlayerModel {
public:

	enum class State {
		Normal,
		Stunned,	// 弾かれて動けない
	};

	/// @brief 何度呼んでもよい(作り直す)
	void Initialize(SHEngine::ModelManager* modelManager);
	void Update(float deltaTime, const PlayerPose& pose);
	void Draw(DCC* dcc, const Camera* camera);

private:

	std::unique_ptr<InstancedModelRenderer> renderer_;
	std::vector<ModelInstance> instances_;

	float time_ = 0.0f;
	float stunned_ = 0.0f;	// Stunned の見た目の強さ (0~1)
};

/// @brief ゲームごとの Player が、毎フレーム PlayerModel に渡す今の状態
struct PlayerPose {
	Vector3 position;
	Vector3 velocity;
	float radius = 0.5f;	// 描画半径(ワールド単位)
	PlayerModel::State state = PlayerModel::State::Normal;
};
