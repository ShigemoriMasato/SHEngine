#pragma once
#include "Data/PathProfile.h"
#include "PathPartEditor.h"
#include <Tool/Viewport/ViewportProjector.h>
#include <deque>
#include <string>
#include <vector>

class BezierEditor;
class Camera;
namespace SHEngine {
	class TextureManager;
	class ModelManager;
	namespace Screen { class Display; }
}

/// @brief 部品構成(PathProfile)を作成・編集するエディタ。
/// Compiled/Binary/PathProfile/ の .bin を一覧表示・編集・保存する。
///
/// 画面構成:
///   左  : 部品構成の選択と、部品のヒエラルキー(追加時に種類を選ぶ)
///   右  : 選択中の部品のインスペクター(種類ごとに中身が違う) と パーティクル使用数
///   3D  : プレビューに選んだベジエパスの上に、部品の形の目安を描く
///
/// 使い方(毎フレーム):
///   editor.Update();
///   editor.DrawWindow();  または ImGuiWindowManager に DrawImGui を登録
///   display->DrawImGui();
///   editor.DrawViewport(camera, display);   // Display の描画の後に呼ぶ
///
/// ショートカット(ウィンドウにフォーカスがあるとき):
///   Ctrl + Z / Ctrl + Y : Undo / Redo
///   Ctrl + S            : 選択中の部品構成を保存
///   Delete              : 選択中の部品を削除
class PathProfileEditor {
public:

	/// @param bezierEditor プレビューに使うパスの取得元(nullptr なら長さを手入力)
	PathProfileEditor(SHEngine::TextureManager* textureManager, SHEngine::ModelManager* modelManager, const BezierEditor* bezierEditor);
	~PathProfileEditor();

	PathProfileEditor(const PathProfileEditor&) = delete;
	PathProfileEditor& operator=(const PathProfileEditor&) = delete;

	/// @brief Undo の確定と変更番号の更新。ウィンドウの開閉に関係なく毎フレーム呼ぶ
	void Update();

	/// @brief ウィンドウの中身を描画する(Begin/End は呼ばない。ImGuiWindowManager 用)
	void DrawImGui();
	/// @brief ImGuiWindowManager を使わずに単独ウィンドウとして描画する
	void DrawWindow();

	/// @brief プレビューに選んだパスの上に、選択中の部品構成を描く
	/// @note display->DrawImGui() の後に呼ぶこと
	void DrawViewport(const Camera* camera, SHEngine::Screen::Display* display);

	// ---- 他のシステムから参照する ----

	/// @brief 編集中の部品構成(無ければ nullptr)
	const PathProfile* GetProfile(const std::string& name) const;
	/// @brief 部品構成が変更されるたびに増える番号。参照側はこれを見て作り直す(無ければ 0)
	uint32_t GetRevision(const std::string& name) const;
	/// @brief 部品構成の名前一覧
	std::vector<std::string> GetProfileNames() const;

	/// @brief 選択中の部品構成を保存する
	bool SaveSelected();
	/// @brief 変更のある部品構成をすべて保存する
	void SaveAll();

private:

	struct Item {
		std::string name;
		/// @brief ディスク上のファイル名(未保存なら空)
		std::string savedName;
		PathProfile profile;
		/// @brief 最後に保存した内容(変更判定用)
		PathProfile savedProfile;
		/// @brief Undo の基準となる最後に確定した内容
		PathProfile committed;
		std::deque<PathProfile> undo;
		std::deque<PathProfile> redo;

		/// @brief revision を最後に上げたときの内容
		PathProfile revisionSource;
		uint32_t revision = 1;

		bool IsDirty() const { return name != savedName || !(profile == savedProfile); }
	};

	// ---- ファイル ----
	void LoadAll();
	bool SaveItem(Item& item);
	void SetStatus(const std::string& message);

	// ---- アイテム ----
	Item* GetSelectedItem();
	PathPart* GetSelectedPart();
	const Item* FindItem(const std::string& name) const;
	void SelectItem(int index);
	void CreateItem();
	void DeleteSelectedItem();
	std::string MakeUniqueName(const std::string& baseName, const Item* ignore) const;

	// ---- 部品 ----
	void AddPart(Item& item, const PathPartEditor& editor);
	void DeleteSelectedPart(Item& item);
	void MovePart(Item& item, int from, int to);
	std::string MakeUniquePartName(const Item& item, const std::string& baseName) const;

	// ---- 編集 ----
	void CommitIfChanged(Item& item);
	void Undo(Item& item);
	void Redo(Item& item);
	void HandleShortcuts();

	// ---- UI ----
	void DrawToolbar();
	void DrawProfileSelector();
	void DrawHierarchy(Item& item);
	void DrawInspector(Item& item);
	void DrawParticleCount(Item& item);
	void DrawPreviewSettings();

	/// @brief プレビューに使う曲線の長さ(パスが無ければ手入力の値)
	float GetPreviewLength() const;
	/// @brief プレビューに使うパスの LUT(無ければ nullptr)
	const BezierFrameLUT* GetPreviewLUT() const;

	SHEngine::TextureManager* textureManager_ = nullptr;
	SHEngine::ModelManager* modelManager_ = nullptr;
	const BezierEditor* bezierEditor_ = nullptr;

	std::vector<Item> items_;
	int selectedItem_ = -1;
	int selectedPart_ = -1;

	PathPartClipboard clipboard_;
	ModelBoundsCache modelBounds_;
	std::vector<std::string> modelNames_;

	// ---- UI の状態 ----
	char nameBuffer_[128] = {};
	char partNameBuffer_[128] = {};
	int partNameBufferOwner_ = -1;
	bool deletePopupRequested_ = false;
	std::string status_;
	float statusTimer_ = 0.0f;
	bool windowFocused_ = false;

	// ---- プレビュー ----
	std::string previewPath_;
	float manualLength_ = 50.0f;
	int capacity_ = 1 << 20;
	bool showPreview_ = true;
	ViewportProjector projector_;

	static constexpr size_t kMaxUndo = 100;
};
