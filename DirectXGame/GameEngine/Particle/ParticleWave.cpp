#include "ParticleWave.h"
#include <Particle/ParticleSystem.h>
#include <imgui/imgui.h>
#include <algorithm>
#include <cmath>
#include <stdexcept>

ParticleWave::ParticleWave(ParticleSystem* system, Shape shape) : system_(system) {
	if (!system_) {
		throw std::invalid_argument("ParticleWave requires a ParticleSystem");
	}

	buffer_ = system_->GetBufferContainer()->Create(BufferType::CBV, sizeof(GPUData), 1, BufferNum::MatchSwapChain, "ParticleWave");

	system_->SetMeshShader(GetShaderPath(shape));
	if (shape == Shape::Surface) {
		system_->SetMSRotationBuffer();
	}
	system_->SetMSBuffer(BufferType::CBV, kRegister, buffer_);

	// 最初のフレームから値が入っているようにする
	Update(0.0f);
}

const char* ParticleWave::GetShaderPath(Shape shape) {
	switch (shape) {
	case Shape::Plane:	return "Mesh/Particle/PlaneWave.MS.hlsl";
	case Shape::Cube:	return "Mesh/Particle/CubeWave.MS.hlsl";
	case Shape::Surface:	return "Mesh/Particle/SurfaceWave.MS.hlsl";
	case Shape::Quad:
	default:			return "Mesh/Particle/QuadWave.MS.hlsl";
	}
}

namespace {
	// time_ が大きくなりすぎないようにする (揺れ終わった後は値が変わっても見た目は同じ)
	constexpr float kMaxTime = 1.0e5f;
}

void ParticleWave::Expand() {
	if (expanding_) {
		return;
	}
	// 今見えている範囲は揺らさない。時間は今の半径まで expandSpeed で広がってきたとみなす
	settledRadius_ = radius_;
	time_ = radius_ / (std::max)(config_.expandSpeed, 1e-3f);
	expanding_ = true;
}

void ParticleWave::Reset() {
	radius_ = 0.0f;
	time_ = 0.0f;
	settledRadius_ = 0.0f;
	expanding_ = false;
}

void ParticleWave::Update(float deltaTime) {
	const float maxRadius = (std::max)(config_.maxRadius, 0.0f);
	if (expanding_) {
		radius_ = (std::min)(radius_ + (std::max)(config_.expandSpeed, 0.0f) * deltaTime, maxRadius);
	} else {
		radius_ = (std::max)(radius_ - (std::max)(config_.shrinkSpeed, 0.0f) * deltaTime, 0.0f);
	}
	// maxRadius を後から小さくしたときも収める
	radius_ = (std::min)(radius_, maxRadius);
	// 狭まった分は、次に広がるときに出現し直すので揺らす
	settledRadius_ = (std::min)(settledRadius_, radius_);

	// 広がりきった後も進める (縁の近くの粒が揺れ終わるまで)
	if (radius_ > 0.0f) {
		time_ = (std::min)(time_ + deltaTime, kMaxTime);
	} else {
		time_ = 0.0f;
	}

	GPUData data;
	data.origin = origin_;
	data.front = radius_;
	data.time = time_;
	data.expandSpeed = (std::max)(config_.expandSpeed, 1e-3f);
	data.amplitude = config_.amplitude;
	data.length = (std::max)(config_.length, 1e-3f);
	data.cycles = (std::max)(config_.cycles, 0.0f);
	data.revealWidth = (std::max)(config_.revealWidth, 0.0f);
	data.settledRadius = settledRadius_;
	buffer_->CopyBuffer(&data, sizeof(GPUData));
}

void ParticleWave::DrawImGui() {
#ifdef USE_IMGUI
	ImGui::DragFloat("波の高さ", &config_.amplitude, 0.01f, -50.0f, 50.0f);
	ImGui::DragFloat("波の間隔", &config_.length, 0.05f, 0.01f, 100.0f);
	ImGui::DragFloat("揺れる回数", &config_.cycles, 0.5f, 0.0f, 10.0f, "%.1f");
	ImGui::SetItemTooltip("0.5 刻みにすると、揺れ終わりで元の位置に戻って止まる");
	ImGui::DragFloat("出現の幅", &config_.revealWidth, 0.05f, 0.0f, 100.0f);
	ImGui::SetItemTooltip("0 より大きければ、範囲の外の粒を隠す");
	ImGui::DragFloat("広がる速さ", &config_.expandSpeed, 0.1f, 0.0f, 1000.0f);
	ImGui::SetItemTooltip("波が進む速さも同じ");
	ImGui::DragFloat("狭まる速さ", &config_.shrinkSpeed, 0.1f, 0.0f, 1000.0f);
	ImGui::DragFloat("最大半径", &config_.maxRadius, 0.1f, 0.0f, 10000.0f);

	ImGui::DragFloat3("中心", &origin_.x, 0.1f);
	if (ImGui::Button("広げる")) {
		Expand();
	}
	ImGui::SameLine();
	if (ImGui::Button("狭める")) {
		Shrink();
	}
	ImGui::SameLine();
	if (ImGui::Button("リセット")) {
		Reset();
	}
	ImGui::Text("半径 %.2f (%s)", radius_, expanding_ ? "広がり中" : "狭まり中");
#endif
}
