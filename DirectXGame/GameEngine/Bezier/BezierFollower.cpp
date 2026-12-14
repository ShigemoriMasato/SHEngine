#include "BezierFollower.h"
#include <Tool/BezierEditor/BezierEditor.h>
#include <imgui/imgui.h>
#include <algorithm>
#include <cmath>

void BezierFollower::SetPath(const BezierEditor* editor, const std::string& name) {
	editor_ = editor;
	pathName_ = name;
}

const BezierFrameLUT* BezierFollower::GetLUT() const {
	if (!editor_) {
		return nullptr;
	}
	const BezierFrameLUT* lut = editor_->GetLUT(pathName_);
	if (!lut || lut->IsEmpty()) {
		return nullptr;
	}
	return lut;
}

bool BezierFollower::HasPath() const {
	return GetLUT() != nullptr;
}

float BezierFollower::GetLength() const {
	const BezierFrameLUT* lut = GetLUT();
	return lut ? lut->GetLength() : 0.0f;
}

void BezierFollower::Reset(float distance) {
	distance_ = distance;
	speed_ = 0.0f;
	direction_ = 1.0f;
	playing_ = false;
	if (const BezierFrameLUT* lut = GetLUT()) {
		distance_ = WrapDistance(*lut, distance_);
	}
}

float BezierFollower::WrapDistance(const BezierFrameLUT& lut, float distance) const {
	const float length = lut.GetLength();
	if (length <= 0.0f) {
		return 0.0f;
	}
	if (lut.IsClosed() || config_.endMode == EndMode::Loop) {
		distance = std::fmod(distance, length);
		return distance < 0.0f ? distance + length : distance;
	}
	return std::clamp(distance, 0.0f, length);
}

void BezierFollower::Update(float deltaTime) {
	// 速さを目標へ近づける
	const float target = playing_ ? (std::max)(config_.maxSpeed, 0.0f) : 0.0f;
	if (speed_ < target) {
		speed_ = (std::min)(speed_ + (std::max)(config_.acceleration, 0.0f) * deltaTime, target);
	} else {
		speed_ = (std::max)(speed_ - (std::max)(config_.deceleration, 0.0f) * deltaTime, target);
	}

	const BezierFrameLUT* lut = GetLUT();
	if (!lut || speed_ <= 0.0f) {
		return;
	}

	const float length = lut->GetLength();
	float next = distance_ + speed_ * direction_ * deltaTime;

	if (!lut->IsClosed()) {
		switch (config_.endMode) {
		case EndMode::Stop:
			if (next <= 0.0f || next >= length) {
				next = std::clamp(next, 0.0f, length);
				speed_ = 0.0f;
				playing_ = false;
			}
			break;
		case EndMode::PingPong:
			// 端を越えた分だけ折り返す
			if (next > length) {
				next = length - (next - length);
				direction_ = -1.0f;
			} else if (next < 0.0f) {
				next = -next;
				direction_ = 1.0f;
			}
			break;
		case EndMode::Loop:
		default:
			break;
		}
	}

	distance_ = WrapDistance(*lut, next);
}

BezierFrame BezierFollower::GetFrame(float offset) const {
	const BezierFrameLUT* lut = GetLUT();
	if (!lut) {
		return {};
	}
	return lut->Sample(WrapDistance(*lut, distance_ + offset));
}

Matrix4x4 BezierFollower::GetMatrix(float offset) const {
	return BezierFrameLUT::ToMatrix(GetFrame(offset));
}

void BezierFollower::DrawImGui() {
#ifdef USE_IMGUI
	ImGui::DragFloat("最高速度", &config_.maxSpeed, 0.1f, 0.0f, 1000.0f);
	ImGui::DragFloat("加速", &config_.acceleration, 0.05f, 0.0f, 1000.0f);
	ImGui::DragFloat("減速", &config_.deceleration, 0.05f, 0.0f, 1000.0f);

	static const char* kEndModeNames[] = { "止まる", "ループ", "折り返す" };
	int endMode = int(config_.endMode);
	if (ImGui::Combo("端に着いたら", &endMode, kEndModeNames, IM_ARRAYSIZE(kEndModeNames))) {
		config_.endMode = EndMode(endMode);
	}

	if (ImGui::Button("Play")) {
		Play();
	}
	ImGui::SameLine();
	if (ImGui::Button("Stop")) {
		Stop();
	}
	ImGui::SameLine();
	if (ImGui::Button("最初に戻す")) {
		Reset();
	}

	if (HasPath()) {
		ImGui::Text("距離 %.2f / %.2f  速さ %.2f", distance_, GetLength(), speed_);
	} else {
		ImGui::Text("パス \"%s\" が見つからない", pathName_.c_str());
	}
#endif
}
