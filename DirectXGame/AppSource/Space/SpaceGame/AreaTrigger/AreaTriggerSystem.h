#pragma once
#include <Space/SpaceGame/Area/AreaGizmo.h>
#include <Space/SpaceGame/Area/AreaGroupSelector.h>
#include <Space/SpaceGame/Area/AreaLineRenderer.h>
#include <Space/SpaceGame/AreaTrigger/AreaTriggerVolume.h>
#include <string>
#include <string_view>
#include <vector>

class Camera;
class SpacePlayer;
struct ModelData;

/// @brief プレイヤーがエリアの中にいるかを答える。何を起こすかは知らず、使う側が毎フレーム問い合わせる。
/// トリガー名はコードで RegisterTrigger し、範囲の配置はEditorで編集・保存する。
/// 1つのトリガーに範囲を複数置ける(どれかに入っていれば中、影響度は一番大きいもの)
///
///   image->SetVisibility(areaTrigger_.GetInfluence(AreaTriggerName::kTitle));
class AreaTriggerSystem {
public:

	/// @param dotModel 範囲の点線に使うモデル(非所有)
	/// @param player 判定する対象(非所有)
	void Initialize(const ModelData* dotModel, const SpacePlayer* player);

	/// @brief トリガーを登録する
	/// @return 同名が既にあれば false(登録しない)
	bool RegisterTrigger(const std::string& name);

	/// @brief プレイヤーの位置で判定し直す。位置が確定した後に1フレーム1回呼ぶ
	void Update();

	// ================- 問い合わせ(未登録の名前なら 0 / false) -================
	/// @brief 影響度(0～1)。中なら 1、外は fadeDistance かけて 0 へ下がる
	float GetInfluence(std::string_view name) const;
	/// @brief 中にいるか(フェードの範囲は含まない)
	bool IsInside(std::string_view name) const;
	/// @brief このフレームに入ったか。最初から中にいた場合も最初の Update で true になる
	bool IsEntered(std::string_view name) const;
	/// @brief このフレームに出たか
	bool IsExited(std::string_view name) const;

	/// @brief 点線のインスタンスを積み直す(表示が有効なときだけ)
	void UpdateRenderer();
	void Draw(DCC* dcc, const Camera* camera);
	/// @brief Editor(ImGuiWindowManagerに登録して使う。Begin/Endは呼び出し側)
	void DrawEditorImGui();
	/// @brief 選択中の範囲のギズモ。Displayの描画の後に呼ぶ
	void DrawGizmo(const Camera* camera);

	/// @brief 配置を保存する
	void Save() const;

private:

	struct Trigger {
		std::string name;
		float influence = 0.0f;
		bool inside = false;
		bool wasInside = false;	// 1フレーム前の inside
	};

	const Trigger* FindTrigger(std::string_view name) const;
	bool IsValidSelection() const;

	/// @brief 新しい範囲をプレイヤーの位置に追加して選択する
	void AddVolume(AreaTriggerVolume volume);

	std::vector<Trigger> triggers_;
	std::vector<AreaTriggerVolume> volumes_;

	const SpacePlayer* player_ = nullptr;

	// ================- 描画 -================
	AreaLineRenderer lineRenderer_;

	// ================- Editor -================
	AreaGroupSelector triggerSelector_;	// 編集するトリガー
	int selected_ = -1;			// volumes_ の番号。常に編集中のトリガーのもの
	int addTypeIndex_ = 0;	// 追加する形状(AreaShapeFactory::GetTypeNames() の番号)
	AreaGizmo gizmo_;
#ifdef USE_IMGUI
	bool showVolumes_ = true;
#else
	bool showVolumes_ = false;
#endif
	// 編集中でないトリガーの範囲も表示する
	bool showOtherTriggers_ = true;
};
