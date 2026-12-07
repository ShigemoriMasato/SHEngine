#pragma once
#include <MoveLimit/MoveLimitVolume.h>
#include <Area/AreaGizmo.h>
#include <Area/AreaGroupSelector.h>
#include <Area/AreaLineRenderer.h>
#include <string>
#include <string_view>
#include <vector>

class Camera;
struct ModelData;

/// @brief 対象の移動制限をまとめて管理する。
/// グループ名と初期状態はコードで RegisterGroup し、ボリュームの配置と所属グループはEditorで編集・保存する。
/// グループを無効にすると、そのグループに属するボリュームが全て判定から外れる。
/// 形状ごとの処理は AreaShape に任せ、ここでは形状の種類を知らない
class MoveLimitSystem {
public:

	/// @param dotModel 範囲の点線に使うモデル(非所有)
	/// @param targetPosition Editorの「対象の位置に追加」用(非所有, nullptr可。渡すならこのクラスより長く生きるもの)
	void Initialize(const ModelData* dotModel, const Vector3* targetPosition);

	/// @brief グループを登録する
	/// @param defaultEnabled 初期状態(Editorの Reset Groups でもこの値に戻る)
	/// @return 同名が既にあれば false(登録しない)
	bool RegisterGroup(const std::string& name, bool defaultEnabled = true);

	/// @brief グループの有効/無効を切り替える
	/// @return 未登録のグループなら false
	bool SetGroupEnabled(std::string_view name, bool enabled);
	bool IsGroupEnabled(std::string_view name) const;

	/// @brief 有効なボリュームで対象(球)の位置を補正する
	/// @param position 対象の中心
	/// @param radius 対象の半径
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

	const Group* FindGroup(std::string_view name) const;
	Group* FindGroup(std::string_view name);
	/// @brief 登録済みかつ有効なグループに属しているか
	bool IsActive(const MoveLimitVolume& volume) const;
	bool IsValidSelection() const;

	/// @brief 新しいボリュームを対象の位置に追加して選択する
	void AddVolume(MoveLimitVolume volume);

	std::vector<Group> groups_;
	std::vector<MoveLimitVolume> volumes_;

	const Vector3* targetPosition_ = nullptr;

	// KeepOutside を数回繰り返す(押し出した先で別のボリュームにめり込むため)
	static constexpr int kPushIterations = 4;

	// ================- 描画 -================
	AreaLineRenderer lineRenderer_;

	// ================- Editor -================
	AreaGroupSelector groupSelector_;	// 編集するグループ
	int selected_ = -1;			// volumes_ の番号。常に編集中のグループのもの
	int addTypeIndex_ = 0;	// 追加する形状(AreaShapeFactory::GetTypeNames() の番号)
	AreaGizmo gizmo_;
#ifdef USE_IMGUI
	bool showVolumes_ = true;
#else
	bool showVolumes_ = false;
#endif
	// 無効なグループのボリュームも(暗く)表示する
	bool showDisabled_ = true;
	// 編集中でないグループの範囲も表示する
	bool showOtherGroups_ = true;
};
