#include "ParticleImage.h"
#include <Tool/Binary/BinaryManager.h>
#include <Tool/Binary/ConfigFile.h>
#include <algorithm>
#include <cassert>
#include <imgui/imgui.h>

// ================================================================
// Config
// ================================================================

bool Particle::Image::Config::DrawImGui() {
	bool changed = false;
#ifdef USE_IMGUI
	changed |= ImGui::DragFloat("1ピクセルの大きさ", &pixelSize, 0.001f, 0.001f, 10.0f);
	changed |= ImGui::DragFloat("霧散する距離", &scatterDistance, 0.05f, 0.0f, 100.0f);
	changed |= ImGui::DragFloat("流れの細かさ", &flowScale, 0.01f, 0.0f, 20.0f);
	changed |= ImGui::SliderFloat("開始のばらつき", &stagger, 0.0f, 0.95f);
	changed |= ImGui::SliderFloat("ランダムさ", &randomness, 0.0f, 2.0f);
	changed |= ImGui::SliderFloat("アルファのしきい値", &alphaThreshold, 0.01f, 1.0f);
	changed |= ImGui::DragFloat3("全体が流れる量", &drift.x, 0.05f);
	changed |= ImGui::ColorEdit4("色", &tint.x);
#endif
	return changed;
}

void Particle::Image::Config::Save(BinaryManager& manager) const {
	manager.Register(pixelSize);
	manager.Register(scatterDistance);
	manager.Register(flowScale);
	manager.Register(stagger);
	manager.Register(alphaThreshold);
	manager.Register(randomness);
	manager.Register(drift);
	manager.Register(tint);
}

void Particle::Image::Config::Load(BinaryManager& manager) {
	Config loaded{};
	manager.Reverse(loaded.pixelSize);
	manager.Reverse(loaded.scatterDistance);
	manager.Reverse(loaded.flowScale);
	manager.Reverse(loaded.stagger);
	manager.Reverse(loaded.alphaThreshold);
	manager.Reverse(loaded.randomness);
	manager.Reverse(loaded.drift);
	manager.Reverse(loaded.tint);
	if (manager.IsFailed()) {
		return;
	}
	loaded.Validate();
	*this = loaded;
}

void Particle::Image::Config::Validate() {
	const Config defaults{};
	pixelSize = ConfigFile::Sanitize(pixelSize, 0.001f, 10.0f, defaults.pixelSize);
	scatterDistance = ConfigFile::Sanitize(scatterDistance, 0.0f, 100.0f, defaults.scatterDistance);
	flowScale = ConfigFile::Sanitize(flowScale, 0.0f, 20.0f, defaults.flowScale);
	// 1 にするとシェーダーで 0 除算になる
	stagger = ConfigFile::Sanitize(stagger, 0.0f, 0.95f, defaults.stagger);
	// 0 にすると透明なピクセルも粒になる
	alphaThreshold = ConfigFile::Sanitize(alphaThreshold, 0.01f, 1.0f, defaults.alphaThreshold);
	randomness = ConfigFile::Sanitize(randomness, 0.0f, 2.0f, defaults.randomness);
	drift.x = ConfigFile::Sanitize(drift.x, -1000.0f, 1000.0f, defaults.drift.x);
	drift.y = ConfigFile::Sanitize(drift.y, -1000.0f, 1000.0f, defaults.drift.y);
	drift.z = ConfigFile::Sanitize(drift.z, -1000.0f, 1000.0f, defaults.drift.z);
	tint = ConfigFile::SanitizeColor(tint, defaults.tint);
}

// ================================================================
// Image
// ================================================================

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

void Particle::Image::ChengeTexture(SHEngine::TextureData* texture) {
	const auto [width, height] = texture->GetSize();
	assert(width * height <= emitter_->GetParticleCount() && "最初の画像より大きい画像には差し替えられない");

	imageSize_[0] = width;
	imageSize_[1] = height;
	emitter_->GetTrigger("Update")->Bind("Image", texture);
	Upload();
}

void Particle::Image::SetConfig(const Config& config) {
	config_ = config;
	config_.Validate();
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
	if (config.DrawImGui()) {
		SetConfig(config);
	}

	ImGui::PopID();
#endif
}
