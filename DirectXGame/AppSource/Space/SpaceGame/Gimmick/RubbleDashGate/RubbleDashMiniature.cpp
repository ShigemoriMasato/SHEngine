#include "RubbleDashMiniature.h"
#include <Tool/Binary/BinaryManager.h>
#include <Tool/Binary/ConfigFile.h>
#include <algorithm>
#include <imgui/imgui.h>

namespace {
	// Miniature.CS.hlsl の並びと合わせる
	constexpr uint32_t kCellGrains = 6 * 6 * 6;
	constexpr uint32_t kBlueCells = 14 * 5;
	constexpr uint32_t kRedCells = 16 * 8 * 3;
	constexpr uint32_t kPieceGrains = 4 * 4 * 4;
	constexpr uint32_t kPieces = 160;
	constexpr uint32_t kDebris = 3000;
	constexpr uint32_t kParticleCount = (kBlueCells * 2 + kRedCells) * kCellGrains + kPieces * kPieceGrains + kDebris;

	constexpr float kMinRadius = 1.0f;
	constexpr float kMaxRadius = 500.0f;
	constexpr float kScatterSpeed = 1.6f;	// 散るときは、集まるときより速くする
}

RubbleDashMiniature::RubbleDashMiniature(SHEngine::BufferContainer* container, ICC* icc)
	: particle_((kParticleCount / 1024 + 1) * 1024, true, container) {
	LoadData();

	particle_.Initialize(icc);
	particle_.SetBlendMode(SHEngine::PSO::BlendStateID::Normal);
	particle_.SetMSRotationBuffer();
	particle_.SetMeshShader("Mesh/Particle/Block.MS.hlsl");
	particle_.SetPixelShader("Game/RubbleDash/RubbleBlock.PS.hlsl");
	particle_.SetDrawProfilePath("RubbleDashGate/[描画] block");

	configBuffer_ = container->Create(BufferType::CBV, sizeof(GPUConfig), 1, BufferNum::MatchSwapChain, "Miniature");

	Particle::Emitter* emitter = particle_.CreateEmitter(int(kParticleCount), icc, "RubbleDashMiniature");
	auto* update = emitter->SetUpdateGraph("Update");
	update->Bind("Miniature", configBuffer_);
	// 保存されたグラフがあればそれを使う
	if (SHEngine::ComputeGraph* graph = update->GetGraph(); graph && graph->HasNoDispatch()) {
		const auto node = graph->AppendDispatch("Particle/ForGame/RubbleDashGate/Miniature.CS.hlsl", "Particles");
		graph->ConnectArgument(node, SHEngine::SlotRequest::Type::CBV, 2, "Miniature");
	}
}

void RubbleDashMiniature::Update(float deltaTime, const Vector3& origin, bool visible) {
	time_ += deltaTime;
	origin_ = origin;
	const float speed = (visible ? 1.0f : -kScatterSpeed) / data_.gatherSeconds;
	gather_ = std::clamp(gather_ + speed * deltaTime, 0.0f, 1.0f);
}

void RubbleDashMiniature::UpdateParticle(ICC* icc) {
	if (gather_ <= 0.0f) {
		return;
	}
	const GPUConfig config = { origin_, data_.radius, data_.yaw, gather_, time_, 0.0f };
	configBuffer_->CopyBuffer(&config, sizeof(config));
	particle_.Update(icc);
}

void RubbleDashMiniature::Draw(DCC* dcc) {
	if (gather_ > 0.0f) {
		particle_.Draw(dcc);
	}
}

void RubbleDashMiniature::DrawImGui() {
#ifdef USE_IMGUI
	if (ImGui::Button("保存")) {
		SaveData();
	}
	ImGui::SameLine();
	if (ImGui::Button("読み込み")) {
		LoadData();
	}
	ImGui::SameLine();
	if (ImGui::Button("既定値に戻す")) {
		data_ = Data{};
	}
	bool changed = ImGui::DragFloat("大きさ (半径)", &data_.radius, 0.1f, kMinRadius, kMaxRadius);
	ImGui::SetItemTooltip("壁も輪も粒も、まとめて変わる。インタラクトエリアと、集まる範囲は変わらない");
	changed |= ImGui::SliderAngle("壁のある向き", &data_.yaw, -180.0f, 180.0f);
	changed |= ImGui::DragFloat("集まる秒数", &data_.gatherSeconds, 0.01f, 0.1f, 10.0f);
	if (changed) {
		data_.Validate();
	}
#endif
}

bool RubbleDashMiniature::SaveData() const {
	return ConfigFile::Save(Data::kFileName, data_);
}

bool RubbleDashMiniature::LoadData() {
	return ConfigFile::Load(Data::kFileName, data_);
}

void RubbleDashMiniature::Data::Save(BinaryManager& manager) const {
	manager.Register(kVersion);
	manager.Register(radius);
	manager.Register(yaw);
	manager.Register(gatherSeconds);
}

bool RubbleDashMiniature::Data::Load(BinaryManager& manager) {
	if (!ConfigFile::ReadVersion(manager, kVersion)) {
		return false;
	}
	manager.Reverse(radius);
	manager.Reverse(yaw);
	manager.Reverse(gatherSeconds);
	return true;
}

void RubbleDashMiniature::Data::Validate() {
	const Data d{};
	radius = ConfigFile::Sanitize(radius, kMinRadius, kMaxRadius, d.radius);
	yaw = ConfigFile::Sanitize(yaw, -3.1416f, 3.1416f, d.yaw);
	gatherSeconds = ConfigFile::Sanitize(gatherSeconds, 0.1f, 10.0f, d.gatherSeconds);
}
