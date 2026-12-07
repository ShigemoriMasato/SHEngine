#include "AreaGizmo.h"
#include <Camera/Camera.h>
#include <Space/SpaceGame/Area/AreaShape.h>
#include <Utility/MatrixFactory.h>
#include <cmath>
#include <cstring>
#include <imgui/imgui.h>
#include <imgui/ImGuizmo.h>

void AreaGizmo::DrawOptionImGui([[maybe_unused]] const AreaShape& shape) {
#ifdef USE_IMGUI
	ImGui::Checkbox("Show Gizmo", &visible_);
	if (shape.CanRotateY()) {
		ImGui::SameLine();
		if (ImGui::RadioButton("Translate", operation_ == Operation::Translate)) {
			operation_ = Operation::Translate;
		}
		ImGui::SameLine();
		if (ImGui::RadioButton("Rotate Y", operation_ == Operation::RotateY)) {
			operation_ = Operation::RotateY;
		}
	}
#endif
}

bool AreaGizmo::Manipulate([[maybe_unused]] AreaShape& shape, [[maybe_unused]] const Camera* camera, [[maybe_unused]] const char* id) {
#ifdef USE_IMGUI
	if (!visible_ || !camera) {
		return false;
	}
	const bool rotate = operation_ == Operation::RotateY && shape.CanRotateY();

	float view[16];
	float projection[16];
	float world[16];
	const Matrix4x4 viewMatrix = camera->GetViewMatrix();
	const Matrix4x4 projectionMatrix = camera->GetProjectionMatrix();
	const Matrix4x4 worldMatrix = Matrix::MakeRotationYMatrix(shape.GetYaw()) * Matrix::MakeTranslationMatrix(shape.GetPivot());
	std::memcpy(view, viewMatrix.m, sizeof(view));
	std::memcpy(projection, projectionMatrix.m, sizeof(projection));
	std::memcpy(world, worldMatrix.m, sizeof(world));

	// 移動はYだけ形状のスナップ量で丸める(ドラッグ開始位置からの移動量がスナップ量の倍数になる)
	const float translateSnap[3] = { 0.0f, shape.GetSnapY(), 0.0f };

	ImGuizmo::PushID(id);
	ImGuizmo::Enable(true);
	const bool changed = rotate
		? ImGuizmo::Manipulate(view, projection, ImGuizmo::ROTATE_Y, ImGuizmo::WORLD, world)
		: ImGuizmo::Manipulate(view, projection, ImGuizmo::TRANSLATE, ImGuizmo::WORLD, world, nullptr, translateSnap);
	ImGuizmo::PopID();

	if (!changed) {
		return false;
	}
	if (rotate) {
		// MakeRotationYMatrix の1行目は (cos, 0, -sin)
		shape.SetYaw(std::atan2(-world[2], world[0]));
	} else {
		shape.SetPivot({ world[12], world[13], world[14] });
	}
	return true;
#else
	return false;
#endif
}
