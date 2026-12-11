#include "InfiniteGuideGrid.h"
#include <Tool/Binary/ConfigFile.h>
#include <Utility/MatrixFactory.h>
#include <cmath>
#include <imgui/imgui.h>

void InfiniteGuideGrid::Initialize(const ModelData* model, SHEngine::BufferContainer* container) {
	if (!renderer_) {
		renderer_ = std::make_unique<InstancedModelRenderer>(model, kMaxCount);
	}
	renderer_->Initialize();
	renderer_->SetPS("Game/Guide/Guide.PS.hlsl");
	renderer_->SetVS("Game/Guide/Guide.VS.hlsl");
	if (!cameraBuffer_) {
		cameraBuffer_ = container->Create(BufferType::CBV, sizeof(Matrix4x4), 1, BufferNum::MatchSwapChain, "CameraPosition");
	}
	renderer_->AddPSBuffer(cameraBuffer_, BufferType::CBV, 1);
	instances_.reserve(kMaxCount);
}

void InfiniteGuideGrid::Update(const Vector3& center, const Vector3& cameraPosition) {
	// ImGuiで範囲外の値が入っても破綻しないよう、毎フレーム検証する
	spacing_ = ConfigFile::Sanitize(spacing_, 0.5f, 1000.0f, 10.0f);
	radius_ = ConfigFile::Sanitize(radius_, 0.01f, 10.0f, 0.08f);

	instances_.clear();
	if (visible_) {
		const float scale = radius_ / renderer_->GetModelRadius();
		// 中心を格子間隔でスナップした点を基準に並べ直すことで、どこまで移動しても途切れない
		const Vector3 snapped = {
			std::round(center.x / spacing_) * spacing_,
			std::round(center.y / spacing_) * spacing_,
			std::round(center.z / spacing_) * spacing_
		};
		for (int y = -kHalfCountY; y <= kHalfCountY; ++y) {
			for (int z = -kHalfCountXZ; z <= kHalfCountXZ; ++z) {
				for (int x = -kHalfCountXZ; x <= kHalfCountXZ; ++x) {
					ModelInstance& instance = instances_.emplace_back();
					const Vector3 position = {
						snapped.x + static_cast<float>(x) * spacing_,
						snapped.y + static_cast<float>(y) * spacing_,
						snapped.z + static_cast<float>(z) * spacing_
					};
					instance.world = Matrix::MakeScaleTranslationMatrix(scale, position);
					instance.color = color_;
					instance.param = { 0.0f, 0.0f, 0.0f, 0.0f };
				}
			}
		}
	}
	renderer_->SetInstances(instances_);
	cameraBuffer_->CopyBuffer(&cameraPosition, sizeof(Vector3));
}

void InfiniteGuideGrid::Draw(DCC* dcc, const Camera* camera) {
	if (!visible_) {
		return;
	}
	renderer_->Draw(dcc, camera);
}

void InfiniteGuideGrid::DrawImGui() {
#ifdef USE_IMGUI
	ImGui::Checkbox("Show Guide", &visible_);
	ImGui::DragFloat("Spacing", &spacing_, 0.1f, 0.5f, 1000.0f);
	ImGui::DragFloat("Radius", &radius_, 0.01f, 0.01f, 10.0f);
	ImGui::ColorEdit4("Color", &color_.x);
#endif
}
