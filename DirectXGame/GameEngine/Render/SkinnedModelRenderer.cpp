#include "SkinnedModelRenderer.h"
#include <Camera/Camera.h>
#include <Render/InstancedModelRenderer.h>
#include <algorithm>

SkinnedModelRenderer::SkinnedModelRenderer(SHEngine::BufferContainer* container, const ModelData* model) {
	const uint32_t jointCount = uint32_t(model->skeleton.joints.size());
	const uint32_t meshCount = uint32_t(model->meshes.size());
	paletteBuffer_ = container->Create(BufferType::SRV, sizeof(Matrix4x4), std::max(jointCount + meshCount, 1u), BufferNum::MatchSwapChain, "Palette");
	worldBuffer_ = container->Create(BufferType::CBV, sizeof(Matrix4x4), 1, BufferNum::MatchSwapChain, "World");

	for (uint32_t i = 0; i < meshCount; ++i) {
		const Mesh& mesh = model->meshes[i];
		if (mesh.position.empty()) {
			continue;
		}
		const std::string name = "Mesh" + std::to_string(i);

		// 1メッシュ = 1マテリアル
		ModelMaterial material{};
		if (!mesh.primitives.empty() && mesh.primitives.front().materialIndex < model->materials.size()) {
			const Material& source = model->materials[mesh.primitives.front().materialIndex];
			material.baseColor = source.baseColor;
			material.textureIndex = source.textureIndex;
		}
		SHEngine::GPUBuffer* materialBuffer = container->Create(BufferType::CBV, sizeof(ModelMaterial), 1, BufferNum::Single, name + "_Material");
		materialBuffer->CopyBuffer(&material, sizeof(ModelMaterial));

		const uint32_t vertexCount = uint32_t(mesh.position.size());
		SHEngine::GPUBuffer* influences = container->Create(BufferType::SRV, sizeof(VertexInfluence), vertexCount, BufferNum::Single, name + "_Influences");
		influences->CopyBuffer(mesh.vertexInfluences.data(), sizeof(VertexInfluence) * vertexCount);

		// ボーンの付いていない頂点が使う行列の番号
		const uint32_t meshMatrixIndex = jointCount + i;
		SHEngine::GPUBuffer* meshBuffer = container->Create(BufferType::CBV, sizeof(uint32_t), 1, BufferNum::Single, name + "_Config");
		meshBuffer->CopyBuffer(&meshMatrixIndex, sizeof(uint32_t));

		auto& renderer = renderers_.emplace_back(std::make_unique<SHEngine::Renderer>(SHEngine::VertexType::Default, mesh));
		renderer->SetVS("Game/Actor/SkinnedModel.VS.hlsl");
		renderer->SetPS("Game/Actor/ActorModel.PS.hlsl");
		renderer->SetUseTexture(true);
		renderer->SetVSBuffers(BufferType::SRV, 0, { paletteBuffer_, influences });
		renderer->SetVSBuffer(BufferType::CBV, 1, worldBuffer_);
		renderer->SetVSBuffer(BufferType::CBV, 2, meshBuffer);
		renderer->SetPSBuffer(BufferType::CBV, 0, materialBuffer);
	}
}

void SkinnedModelRenderer::SetPose(const std::vector<Matrix4x4>& palette) {
	const size_t count = std::min(palette.size(), size_t(paletteBuffer_->GetNum()));
	if (count > 0) {
		paletteBuffer_->CopyBuffer(palette.data(), sizeof(Matrix4x4) * count);
	}
}

void SkinnedModelRenderer::SetWorldMatrix(const Matrix4x4& world) {
	worldBuffer_->CopyBuffer(&world, sizeof(Matrix4x4));
}

void SkinnedModelRenderer::SetPS(const std::string& shaderName) {
	for (auto& renderer : renderers_) {
		renderer->SetPS(shaderName);
	}
}

void SkinnedModelRenderer::SetPSBuffer(BufferType type, int registerNumber, SHEngine::GPUBuffer* buffer) {
	for (auto& renderer : renderers_) {
		renderer->SetPSBuffer(type, registerNumber, buffer);
	}
}

void SkinnedModelRenderer::Draw(DCC* dcc, const Camera* camera) {
	if (!camera) {
		return;
	}
	for (auto& renderer : renderers_) {
		renderer->SetVSBuffer(BufferType::CBV, 0, camera->GetVPBuffer());
		renderer->Draw(dcc);
	}
}
