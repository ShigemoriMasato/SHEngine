#include "AreaLineRenderer.h"
#include <Utility/MatrixFactory.h>
#include <Utility/MyMath.h>
#include <algorithm>
#include <cmath>

void AreaLineRenderer::Initialize(const ModelData* dotModel) {
	if (!renderer_) {
		renderer_ = std::make_unique<InstancedModelRenderer>(dotModel, kMaxInstanceCount);
	}
	renderer_->Initialize();
	modelRadius_ = renderer_->GetModelRadius();
	instances_.reserve(kMaxInstanceCount);
}

void AreaLineRenderer::Begin() {
	instances_.clear();
}

void AreaLineRenderer::AddShape(const AreaShape& shape, const Vector4& color) {
	lineBuffer_.clear();
	shape.CollectLines(lineBuffer_);
	for (const AreaLine& line : lineBuffer_) {
		AddLineDots(line, color);
	}
}

void AreaLineRenderer::End() {
	renderer_->SetInstances(instances_);
}

void AreaLineRenderer::Draw(DCC* dcc, const Camera* camera) {
	if (instances_.empty()) {
		return;
	}
	renderer_->Draw(dcc, camera);
}

void AreaLineRenderer::AddLineDots(const AreaLine& line, const Vector4& color) {
	const Vector3 diff = line.to - line.from;
	const float length = std::sqrt(MyMath::dot(diff, diff));
	if (!std::isfinite(length) || length <= 0.0f) {
		AddDot(line.from, color);
		return;
	}
	// 終点は次の線分の始点と重なるので打たない
	const int count = std::clamp(static_cast<int>(length / kDotSpacing), 1, kMaxDotsPerLine);
	for (int i = 0; i < count; ++i) {
		const float t = static_cast<float>(i) / static_cast<float>(count);
		AddDot(line.from + diff * t, color);
	}
}

void AreaLineRenderer::AddDot(const Vector3& position, const Vector4& color) {
	if (instances_.size() >= kMaxInstanceCount) {
		return;
	}
	ModelInstance instance;
	instance.world = Matrix::MakeScaleTranslationMatrix(kDotRadius / modelRadius_, position);
	instance.color = color;
	instance.param = { 0.0f, 0.0f, 0.0f, 0.0f };
	instances_.push_back(instance);
}
