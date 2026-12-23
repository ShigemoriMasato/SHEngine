#pragma once
#include <InteractArea/InteractAreaSystem.h>
#include <string>

/// @brief 1つのエリアだけを操作する窓口。エリアの実体は InteractAreaSystem が持つ
/// 登録する前に呼んでも何も起きない (押されていない扱いになる)
class InteractAreaHandle {
public:

	/// @brief エリアを登録し、このエリアを操作できるようにする。登録済みの名前なら Active・入力を受け付ける状態に戻す
	/// @param system 非所有。この窓口より長く生きていること
	void Register(InteractAreaSystem* system, const std::string& name, const CylinderShape& defaultShape) {
		system_ = system;
		name_ = name;
		system_->Register(name_, defaultShape);
	}

	/// @brief 中にいて、反応する対象になっているか
	bool IsInside() const { return system_ && system_->IsInside(name_); }
	/// @brief このフレームに、中でインタラクトを押したか
	bool IsInteracted() const { return system_ && system_->IsInteracted(name_); }
	InteractAreaSystem::State GetState() const {
		return system_ ? system_->GetState(name_) : InteractAreaSystem::State::Active;
	}
	/// @brief エリアの底の中心を原点にする行列
	Matrix4x4 GetMatrix() const { return system_ ? system_->GetMatrix(name_) : Matrix4x4::Identity(); }

	void SetState(InteractAreaSystem::State state) {
		if (system_) {
			system_->SetState(name_, state);
		}
	}
	/// @brief 入力を受け付けるか。連打で続けて反応するのを防ぐ
	void SetAcceptInput(bool accept) {
		if (system_) {
			system_->SetAcceptInput(name_, accept);
		}
	}

private:

	InteractAreaSystem* system_ = nullptr;
	std::string name_;
};
