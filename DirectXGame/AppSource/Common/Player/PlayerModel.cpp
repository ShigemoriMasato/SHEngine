#include "PlayerModel.h"
#include <SHEngine.h>
#include <Utility/MatrixFactory.h>
#include <cmath>

namespace {
	constexpr float kStateSharpness = 14.0f;	// 状態が切り替わる速さ (1/秒)
	constexpr float kStunnedDarkness = 0.45f;	// 弾かれている間に暗くなる割合
	constexpr float kStunnedShake = 0.18f;		// 弾かれている間の揺れ (半径に対する割合)
}

void PlayerModel::Initialize(SHEngine::ModelManager* modelManager) {
	renderer_ = std::make_unique<InstancedModelRenderer>(modelManager->GetModelData(SHEngine::TestModel::Sphere), 1);
	renderer_->Initialize();
	instances_.assign(1, ModelInstance{});
	time_ = 0.0f;
	stunned_ = 0.0f;
}

void PlayerModel::Update(float deltaTime, const PlayerPose& pose) {
	if (!renderer_) {
		return;
	}

	time_ += deltaTime;
	const float target = pose.state == State::Stunned ? 1.0f : 0.0f;
	stunned_ += (target - stunned_) * (1.0f - std::exp(-kStateSharpness * deltaTime));

	const float shake = pose.radius * kStunnedShake * stunned_;
	const Vector3 offset = { std::sin(time_ * 91.0f) * shake, std::sin(time_ * 113.0f + 1.0f) * shake, 0.0f };
	const float brightness = 1.0f - kStunnedDarkness * stunned_;

	// 描画半径が pose.radius になるよう、モデルの実寸からスケールする
	const float scale = pose.radius / renderer_->GetModelRadius();
	ModelInstance& instance = instances_.front();
	instance.world = Matrix::MakeScaleTranslationMatrix(scale, pose.position + offset);
	instance.color = { brightness, brightness, brightness, 1.0f };
	renderer_->SetInstances(instances_);
}

void PlayerModel::Draw(DCC* dcc, const Camera* camera) {
	if (renderer_) {
		renderer_->Draw(dcc, camera);
	}
}
