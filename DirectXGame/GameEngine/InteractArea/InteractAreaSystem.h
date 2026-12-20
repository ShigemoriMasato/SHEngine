#pragma once
#include <Area/AreaGizmo.h>
#include <Area/AreaShape.h>
#include <Utility/Matrix.h>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

class BinaryManager;
class Camera;

/// @brief 「中に入ってボタンを押した」を答える。何を起こすかは知らず、使う側が毎フレーム問い合わせる。
/// 見た目は InteractAreaRenderer が担当する。
/// 反応するのは常に1つだけ(線がつながる距離にあるもののうち、中にいるものを優先し、次に近いもの)
///
///   if (interactArea_.IsInteracted(InteractAreaName::kWall)) { ... }
///
/// 状態と入力の受け付けは自分では変えない。何回押したら次の状態か、いつまで連打を防ぐかは使う側が決めて指定する
///
///   interactArea_.SetState(InteractAreaName::kWall, InteractAreaSystem::State::WaitInitialize);	// 次に押したら初期化
///   interactArea_.SetAcceptInput(InteractAreaName::kWall, false);	// 連打を防ぐ。落ち着いたら true に戻す
class InteractAreaSystem {
public:

	/// @brief エリアの状態。SetState で外から切り替える。判定も動きも同じで、色だけが変わる
	enum class State {
		Active,			// 押すと、そのエリアの本来の処理が起きる
		WaitInitialize,	// 使い切って、押すと初期化される
	};

	/// @brief 状態ごとの色
	struct ColorPreset {
		Vector4 outsideColor;	// プレイヤーが外にいるとき
		Vector4 insideColor;	// プレイヤーが中にいるとき
		Vector4 nearColor;		// プレイヤーの近くの粒

		void Save(BinaryManager& manager) const;
		void Load(BinaryManager& manager);
		/// @brief NaN/Infや範囲外の色を defaults の値に戻す
		void Validate(const ColorPreset& defaults);
		/// @return 値を変更したら true
		bool DrawImGui(const char* label);
	};

	/// @brief 全エリア共通の設定。Editorで編集し、配置と一緒に保存する
	struct Config {
		float linkScale = 3.0f;		// 線がつながる距離 = 判定の半径 * linkScale (1以上)
		ColorPreset activeColors = {
			{ 0.937f, 0.624f, 0.153f, 1.0f },	// 金
			{ 1.0f, 1.0f, 1.0f, 1.0f },			// 白
			{ 0.2f, 0.8f, 1.0f, 1.0f },			// 水色
		};
		// 枯れて見えるように、明るさと鮮やかさを落とす
		ColorPreset waitInitializeColors = {
			{ 0.16f, 0.14f, 0.11f, 1.0f },		// 暗い灰色
			{ 0.45f, 0.42f, 0.36f, 1.0f },		// 灰色
			{ 0.25f, 0.32f, 0.34f, 1.0f },		// くすんだ灰青
		};

		void Save(BinaryManager& manager) const;
		/// @param version InteractAreas.bin のバージョン
		bool Load(BinaryManager& manager, uint32_t version);
		/// @brief NaN/Infは既定値へ、範囲外はClampする
		void Validate();
		/// @return 値を変更したら true
		bool DrawImGui();
	};

	/// @brief 配置された1つのエリア。形状と名前は保存し、状態は実行中だけ持つ
	struct Area {
		std::string name;
		CylinderShape shape;
		// ---- 実行中状態(保存しない) ----
		State state = State::Active;
		bool acceptInput = true;	// false の間は、押しても反応しない
	};

	/// @brief 保存された共通の設定を読み込む。無ければ既定値
	InteractAreaSystem();

	/// @brief エリアを登録する。保存された配置があればそれを、無ければ defaultShape を使う。
	/// 登録済みなら配置は変えず、Active・入力を受け付ける状態に戻すだけ
	void Register(const std::string& name, const CylinderShape& defaultShape);

	/// @brief 判定し直す。対象の位置が確定した後に1フレーム1回呼ぶ
	/// @param pressed このフレームにインタラクトを押したか
	void Update(const Vector3& targetPosition, bool pressed);

	/// @brief 状態を切り替える。色はなめらかに移り変わる
	void SetState(std::string_view name, State state);
	/// @brief 入力を受け付けるか。連打で続けて反応するのを短い間だけ防ぐためのもので、見た目は変わらない
	/// @note 次の Update から効く
	void SetAcceptInput(std::string_view name, bool accept);
	/// @brief 現在の状態。未登録の名前なら Active
	State GetState(std::string_view name) const;

	// ================- 問い合わせ(未登録の名前なら false) -================
	/// @brief 中にいて、反応する対象になっているか
	bool IsInside(std::string_view name) const;
	/// @brief このフレームに、中でインタラクトを押したか。入力を受け付けない間は false
	bool IsInteracted(std::string_view name) const;
	/// @brief エリアの底の中心を原点にする行列。演出をエリアに付けて動かすときの親行列にする。未登録の名前なら単位行列
	Matrix4x4 GetMatrix(std::string_view name) const;

	// ================- 見た目用 -================
	const std::vector<Area>& GetAreas() const { return areas_; }
	const Config& GetConfig() const { return config_; }
	/// @brief 線がつながる距離(中心軸から)
	float GetLinkDistance(const Area& area) const { return area.shape.GetRadius() * config_.linkScale; }
	/// @brief 反応する対象の番号。線がつながる距離にエリアが無ければ -1
	int GetCurrentIndex() const { return current_; }
	bool IsCurrentInside() const { return inside_; }
	bool IsCurrentInteracted() const { return interacted_; }

	/// @brief エリアの中心軸上で、point に一番近い点。高さが合っていれば真横になる
	static Vector3 GetNearestPointOnAxis(const CylinderShape& shape, const Vector3& point);

	// ================- Editor -================
	/// @brief Editor(ImGuiWindowManagerに登録して使う。Begin/Endは呼び出し側)
	void DrawEditorImGui();
	/// @brief 選択中のエリアのギズモ。Displayの描画の後に呼ぶ
	void DrawGizmo(const Camera* camera);

	/// @brief 配置と設定を保存する
	void Save() const;

private:

	bool IsCurrent(std::string_view name) const;
	bool IsValidSelection() const;

	Config config_;
	std::vector<Area> areas_;

	// ================- 判定結果 -================
	int current_ = -1;
	bool inside_ = false;
	bool interacted_ = false;
	Vector3 targetPosition_ = {};	// Editorの Move To Player 用

	// ================- Editor -================
	int selected_ = -1;
	AreaGizmo gizmo_;
};
