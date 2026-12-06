#pragma once
#include <Utility/DataStructures.h>
#include <Utility/Matrix.h>

class Camera;
struct ImVec2;
struct ImDrawList;
namespace SHEngine::Screen { class Display; }

/// @brief Display(ImGui 上に表示しているゲーム画面)の上に 3D の線や点を重ねて描くための座標変換。
/// フレームごとに Begin でカメラと Display を設定してから使う。
/// @note Display::DrawImGui の後に使うこと(Display の位置とサイズがそこで決まる)
class ViewportProjector {
public:

	/// @brief カメラと Display から変換を準備する
	/// @return Display がまだ描画されていない(サイズが 0 / DrawList が無い)場合は false
	bool Begin(const Camera* camera, SHEngine::Screen::Display* display);

	/// @brief ワールド座標を Display 上の ImGui 座標に変換する。カメラの後ろなら false
	bool Project(const Vector3& world, ImVec2& out) const;
	/// @brief Display 上の ImGui 座標から、高さ height の水平面上の点を求める
	bool Unproject(const ImVec2& screen, float height, Vector3& out) const;
	/// @brief マウスが Display の画像の範囲内にあるか
	bool IsMouseInside() const;

	/// @brief Display の範囲で描画を切り抜く(PushClipRect / PopClipRect)
	void PushClip() const;
	void PopClip() const;
	/// @brief 線分を描く(両端がカメラの前にあるときだけ)
	void AddLine(const Vector3& a, const Vector3& b, unsigned int color, float thickness = 1.0f) const;

	ImDrawList* GetDrawList() const { return drawList_; }
	const Camera* GetCamera() const { return camera_; }

private:

	const Camera* camera_ = nullptr;
	ImDrawList* drawList_ = nullptr;
	Matrix4x4 viewProjection_ = Matrix4x4::Identity();
	Matrix4x4 inverseViewProjection_ = Matrix4x4::Identity();
	Vector2 pos_ = { 0.0f, 0.0f };
	Vector2 size_ = { 0.0f, 0.0f };
};
