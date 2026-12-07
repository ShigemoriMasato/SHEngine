#include "ParticleImage.h"
#include <algorithm>
#include <imgui/imgui.h>

Particle::Image::Image(ParticleSystem* particleSystem, SHEngine::TextureData* texture, ICC* icc) {
	const auto [width, height] = texture->GetSize();
	imageSize_[0] = width;
	imageSize_[1] = height;

	// 同じ名前のエミッターは ComputeGraph を共有する (引数はエミッターごと)
	emitter_ = particleSystem->CreateEmitter(int(width * height), icc, "Image");
	configBuffer_ = emitter_->GetBufferContainer()->Create(BufferType::CBV, sizeof(GPUConfig), 1, BufferNum::MatchSwapChain, "ImageConfig");

	SetupGraph(texture);
	Upload();
}

Particle::Image::~Image() {
	// 実際の解放は次の ParticleSystem::Update で行われる
	emitter_->Release();
}

void Particle::Image::SetupGraph(SHEngine::TextureData* texture) {
	using Type = SHEngine::SlotRequest::Type;

	SHEngine::ComputeTrigger* trigger = emitter_->SetUpdateGraph("Update");
	trigger->Bind("ImageConfig", configBuffer_);
	trigger->Bind("Image", texture);

	SHEngine::ComputeGraph* graph = trigger->GetGraph();
	if (!graph || !graph->HasNoDispatch()) {
		// 保存されたグラフか、先に作られた Image が組み立てたグラフを使う
		return;
	}
	const SHEngine::GraphNodeID id = graph->AppendDispatch("Particle/Image/Update.CS.hlsl", "Particles");
	graph->ConnectArgument(id, Type::CBV, 1, "ImageConfig");
	graph->ConnectArgument(id, Type::Texture, 1, "Image");
}

void Particle::Image::SetVisibility(float visibility) {
	visibility_ = std::clamp(visibility, 0.0f, 1.0f);
	Upload();
}

void Particle::Image::SetTransform(const Matrix4x4& world) {
	emitter_->SetParentMatrix(world);
}

void Particle::Image::SetConfig(const Config& config) {
	config_ = config;
	// 1 にするとシェーダーで 0 除算になる
	config_.stagger = std::clamp(config_.stagger, 0.0f, 0.95f);
	Upload();
}

void Particle::Image::Upload() {
	GPUConfig gpu{};
	gpu.imageSize[0] = imageSize_[0];
	gpu.imageSize[1] = imageSize_[1];
	gpu.visibility = visibility_;
	gpu.pixelSize = config_.pixelSize;
	gpu.scatterDistance = config_.scatterDistance;
	gpu.flowScale = config_.flowScale;
	gpu.stagger = config_.stagger;
	gpu.alphaThreshold = config_.alphaThreshold;
	gpu.drift = config_.drift;
	gpu.randomness = config_.randomness;
	gpu.tint = config_.tint;
	configBuffer_->CopyBuffer(&gpu, sizeof(gpu));
}

void Particle::Image::DrawImGui() {
#ifdef USE_IMGUI
	ImGui::PushID(this);

	float visibility = visibility_;
	if (ImGui::SliderFloat("Visibility", &visibility, 0.0f, 1.0f)) {
		SetVisibility(visibility);
	}

	Config config = config_;
	bool changed = false;
	changed |= ImGui::DragFloat("1ピクセルの大きさ", &config.pixelSize, 0.001f, 0.001f, 10.0f);
	changed |= ImGui::DragFloat("霧散する距離", &config.scatterDistance, 0.05f, 0.0f, 100.0f);
	changed |= ImGui::DragFloat("流れの細かさ", &config.flowScale, 0.01f, 0.0f, 20.0f);
	changed |= ImGui::SliderFloat("開始のばらつき", &config.stagger, 0.0f, 0.95f);
	changed |= ImGui::SliderFloat("ランダムさ", &config.randomness, 0.0f, 2.0f);
	changed |= ImGui::SliderFloat("アルファのしきい値", &config.alphaThreshold, 0.01f, 1.0f);
	changed |= ImGui::DragFloat3("全体が流れる量", &config.drift.x, 0.05f);
	changed |= ImGui::ColorEdit4("色", &config.tint.x);
	if (changed) {
		SetConfig(config);
	}

	ImGui::PopID();
#endif
}
