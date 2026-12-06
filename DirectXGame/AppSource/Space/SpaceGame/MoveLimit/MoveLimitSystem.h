#pragma once
#include <Space/SpaceGame/MoveLimit/MoveLimitVolume.h>
#include <Space/SpaceGame/Render/InstancedModelRenderer.h>
#include <string>
#include <string_view>
#include <vector>

class Camera;
class SpacePlayer;
struct ModelData;

/// @brief プレイヤーの移動制限をまとめて管理する。
/// グループ名と初期状態はコードで RegisterGroup し、ボリュームの配置と所属グループはEditorで編集・保存する。
/// グループを無効にすると、そのグループに属するボリュームが全て判定から外れる。
/// 形状ごとの処理は MoveLimitShape に任せ、ここでは形状の種類を知らない
class MoveLimitSystem {
public:

	/// @param dotModel 範囲の点線に使うモデル(非所有)
	/// @param player 「プレイヤーの位置に追加」用(非所有, nullptr可)
	void Initialize(const ModelData* dotModel, const SpacePlayer* player);

	/// @brief グループを登録する
	/// @param defaultEnabled 初期状態(Editorの Reset Groups でもこの値に戻る)
	/// @return 同名が既にあれば false(登録しない)
	bool RegisterGroup(const std::string& name, bool defaultEnabled = true);

	/// @brief グループの有効/無効を切り替える
	/// @return 未登録のグループなら false
	bool SetGroupEnabled(std::string_view name, bool enabled);
	bool IsGroupEnabled(std::string_view name) const;

	/// @brief 有効なボリュームでプレイヤー(球)の位置を補正する
	/// @param position プレイヤーの中心
	/// @param radius プレイヤーの半径
	/// @return 補正後の位置
	Vector3 Resolve(const Vector3& position, float radius) const;

	/// @brief 点線のインスタンスを積み直す(表示が有効なときだけ)
	void UpdateRenderer();
	void Draw(DCC* dcc, const Camera* camera);
	/// @brief Editor(ImGuiWindowManagerに登録して使う。Begin/Endは呼び出し側)
	void DrawEditorImGui();
	/// @brief 選択中ボリュームのギズモ。Displayの描画の後に呼ぶ
	void DrawGizmo(const Camera* camera);

	/// @brief 配置を保存する
	void Save() const;

private:

	struct Group {
		std::string name;
		bool defaultEnabled = true;
		bool enabled = true;
	};

	enum class GizmoOperation {
		Translate,
		RotateY,
	};

	const Group* FindGroup(std::string_view name) const;
	Group* FindGroup(std::string_view name);
	/// @brief 登録済みかつ有効なグループに属しているか
	bool IsActive(const MoveLimitVolume& volume) const;
	bool IsValidSelection() const;

	/// @brief 新しいボリュームをプレイヤーの位置に追加して選択する
	void AddVolume(MoveLimitVolume volume);

	// ---- 描画 ----
	void AddLineDots(const MoveLimitLine& line, const Vector4& color);
	void AddDot(const Vector3& position, const Vector4& color);

	std::vector<Group> groups_;
	std::vector<MoveLimitVolume> volumes_;

	const SpacePlayer* player_ = nullptr;

	// KeepOutside を数回繰り返す(押し出した先で別のボリュームにめり込むため)
	static constexpr int kPushIterations = 4;

	// ================- 描画 -================
	static constexpr uint32_t kMaxInstanceCount = 32768;
	static constexpr int kMaxDotsPerLine = 512;
	static constexpr float kDotSpacing = 0.5f;
	static constexpr float kDotRadius = 0.05f;

	InstancedModelRenderer renderer_;
	std::vector<ModelInstance> instances_;
	std::vector<MoveLimitLine> lineBuffer_;
	float modelRadius_ = 0.5f;

	// ================- Editor -================
	int selected_ = -1;
	int addTypeIndex_ = 0;	// 追加する形状(MoveLimitShapeFactory::GetTypeNames() の番号)
	GizmoOperation gizmoOperation_ = GizmoOperation::Translate;
	bool showGizmo_ = true;
#ifdef USE_IMGUI
	bool showVolumes_ = true;
#else
	bool showVolumes_ = false;
#endif
	// 無効なグループのボリュームも(暗く)表示する
	bool showDisabled_ = true;
};
