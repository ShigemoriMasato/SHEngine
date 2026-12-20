#pragma once
#include "Data/BezierPath.h"
#include "Data/BezierFrameLUT.h"
#include <Tool/Viewport/ViewportProjector.h>
#include <deque>
#include <string>
#include <vector>

class Camera;
struct ImDrawList;
struct ImVec2;
namespace SHEngine::Screen { class Display; }

/// @brief ImGui でベジエ曲線(BezierPath)を作成・編集するエディタ。
/// Compiled/Binary/BezierPath/ の .bin をパスとして一覧表示・編集・保存する。
///
/// 使い方(毎フレーム):
///   editor.Update();                                   // LUT の更新と Undo の確定
///   editor.DrawWindow();  または ImGuiWindowManager に DrawImGui を登録
///   display->DrawImGui(); ImGuizmo::OriginalSetRect(display);
///   editor.DrawViewport(camera, display);              // 3D 表示とギズモ(Display の描画の後に呼ぶ)
///
/// ビューポートの操作:
///   左クリック          : 制御点・ハンドルを選択(ギズモで移動)
///   Ctrl + 左クリック    : 末尾に制御点を追加(選択中の点、なければ最後の点の高さの水平面上)
///   Delete              : 選択中の制御点を削除
///   Ctrl + Z / Ctrl + Y : Undo / Redo
///   Ctrl + S            : 選択中のパスを保存
class BezierEditor {
public:

	BezierEditor();
	~BezierEditor();

	BezierEditor(const BezierEditor&) = delete;
	BezierEditor& operator=(const BezierEditor&) = delete;

	/// @brief Auto ハンドルと LUT の更新、Undo の確定。ウィンドウの開閉に関係なく毎フレーム呼ぶ
	void Update();

	/// @brief ウィンドウの中身を描画する(Begin/End は呼ばない。ImGuiWindowManager 用)
	void DrawImGui();
	/// @brief ImGuiWindowManager を使わずに単独ウィンドウとして描画する
	void DrawWindow();

	/// @brief Display の上に曲線を描画し、選択中の制御点・ハンドルをギズモで編集する
	/// @note display->DrawImGui() と ImGuizmo::OriginalSetRect() の後に呼ぶこと
	void DrawViewport(const Camera* camera, SHEngine::Screen::Display* display);

	// ---- 他のシステムから参照する ----

	/// @brief 編集中のパス(無ければ nullptr)
	const BezierPath* GetPath(const std::string& name) const;
	/// @brief 編集中のパスの LUT(無ければ nullptr)
	const BezierFrameLUT* GetLUT(const std::string& name) const;
	/// @brief パスが変更されるたびに増える番号。参照側はこれを見て作り直す(無ければ 0)
	uint32_t GetRevision(const std::string& name) const;
	/// @brief パス名の一覧
	std::vector<std::string> GetPathNames() const;

	/// @brief パスに親行列を割り当てる。ビューポートでの表示・選択・ギズモ編集にだけ使い、パスのデータ(ローカル座標)は変えない
	/// @return パスが無ければ false
	bool SetParentMatrix(const std::string& name, const Matrix4x4& parent);
	/// @brief 親行列を外す(単位行列に戻す)
	void ClearParentMatrix(const std::string& name);

	/// @brief 選択中のパスを保存する
	bool SaveSelected();
	/// @brief 変更のあるパスをすべて保存する
	void SaveAll();

private:

	struct Item {
		std::string name;
		/// @brief ディスク上のファイル名(未保存なら空)
		std::string savedName;
		BezierPath path;
		/// @brief 最後に保存した内容(変更判定用)
		BezierPath savedPath;
		/// @brief Undo の基準となる最後に確定した内容
		BezierPath committed;
		std::deque<BezierPath> undo;
		std::deque<BezierPath> redo;

		BezierFrameLUT lut;
		/// @brief LUT を作ったときの内容
		BezierPath lutSource;
		float lutSpacing = 0.0f;
		bool lutBuilt = false;
		uint32_t revision = 1;

		/// @brief ビューポートで使う親行列(ローカル → ワールド)と、その逆行列
		Matrix4x4 parentMatrix = Matrix4x4::Identity();
		Matrix4x4 inverseParentMatrix = Matrix4x4::Identity();
		bool hasParent = false;

		/// @brief パスのローカル座標をワールド座標に変換する
		Vector3 ToWorld(const Vector3& local) const { return hasParent ? local * parentMatrix : local; }
		/// @brief ワールド座標をパスのローカル座標に変換する
		Vector3 ToLocal(const Vector3& world) const { return hasParent ? world * inverseParentMatrix : world; }

		bool IsDirty() const { return name != savedName || !(path == savedPath); }
	};

	/// @brief 選択中の要素(制御点そのものか、どちらかのハンドルか)
	enum class Part {
		kPoint,
		kInHandle,
		kOutHandle,
	};

	// ---- ファイル ----
	void LoadAll();
	bool SaveItem(Item& item);
	void SetStatus(const std::string& message);

	// ---- アイテム ----
	Item* GetSelectedItem();
	Item* FindItem(const std::string& name);
	const Item* FindItem(const std::string& name) const;
	void SelectItem(int index);
	void CreateItem();
	void DeleteSelectedItem();
	std::string MakeUniqueName(const std::string& baseName, const Item* ignore) const;

	// ---- 編集 ----
	void CommitIfChanged(Item& item);
	void Undo(Item& item);
	void Redo(Item& item);
	void SelectPoint(int index, Part part = Part::kPoint);
	void DeleteSelectedPoint(Item& item);
	void InsertPointAfterSelected(Item& item);
	void HandleShortcuts(Item* item, bool viewportHovered);

	// ---- UI ----
	void DrawToolbar();
	void DrawItemList();
	void DrawPathSettings(Item& item);
	void DrawPointList(Item& item);
	void DrawPointInspector(Item& item);
	void DrawViewOptions();

	// ---- ビューポート ----
	void DrawPathOverlay(ImDrawList* drawList, const Item& item, bool selected) const;
	void DrawControlPoints(ImDrawList* drawList, const Item& item) const;
	void PickInViewport(Item* item);
	void ManipulateGizmo(Item& item);
	/// @brief ワールド座標を Display 上の ImGui 座標に変換する。カメラの後ろなら false
	bool Project(const Vector3& world, ImVec2& out) const;
	/// @brief Display 上の ImGui 座標から、高さ height の水平面上の点を求める
	bool Unproject(const ImVec2& screen, float height, Vector3& out) const;

	std::vector<Item> items_;
	int selectedItem_ = -1;
	int selectedPoint_ = -1;
	Part selectedPart_ = Part::kPoint;

	// ---- UI の状態 ----
	char nameBuffer_[128] = {};
	bool deletePopupRequested_ = false;
	std::string status_;
	float statusTimer_ = 0.0f;
	bool isGizmoUsing_ = false;
	/// @brief このフレームでギズモの上にカーソルがある(またはドラッグ中)か。ImGuizmo の PushID の内側で取得する
	bool isGizmoHovered_ = false;

	// ---- ビューポートの状態(DrawViewport の間だけ有効) ----
	const Camera* camera_ = nullptr;
	ViewportProjector projector_;

	// ---- 表示設定 ----
	float lutSpacing_ = 0.05f;
	bool showFrames_ = true;
	float frameInterval_ = 1.0f;
	float frameWidth_ = 0.6f;
	bool showAllHandles_ = false;
	bool showOtherPaths_ = true;

	// ---- ショートカットの受付(前のフレームの状態) ----
	bool windowFocused_ = false;
	bool viewportHovered_ = false;

	static constexpr size_t kMaxUndo = 100;
};
