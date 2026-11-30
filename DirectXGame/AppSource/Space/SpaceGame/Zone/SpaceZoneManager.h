#pragma once
#include <Space/SpaceGame/Zone/IZoneEvent.h>
#include <Space/SpaceGame/Zone/SpaceZoneLayout.h>
#include <Space/SpaceGame/Zone/SpaceZoneRenderer.h>
#include <functional>
#include <memory>
#include <string>
#include <type_traits>
#include <vector>

struct SpaceInput;
struct ModelData;

/// @brief ゾーン(緑のエリア)をまとめて管理する。
/// ゾーンの種類と既定の配置はコードで AddZone し、配置と並び順だけをEditorで編集・保存する。
/// プレイヤーがゾーン内で Interact するとイベントを生成し、終わるとそのゾーンはクールダウンの間 非表示・受付停止になる。
/// 同時に動くイベントは1つだけ
class SpaceZoneManager {
public:

	using EventCreator = std::function<std::unique_ptr<IZoneEvent>()>;

	/// @param baseContext イベントへ渡す共通部分(ゾーン固有の項目はこちらで埋める)
	/// @param dotModel 円柱・ガイド線の点に使うモデル(非所有)
	/// @param origin 「初期位置に近い順に並べる」の基準点
	void Initialize(const ZoneContext& baseContext, const ModelData* dotModel, const Vector3& origin);

	/// @brief ゾーンを登録する。配置ファイルに同名の配置があればそちらを使う。
	/// 並び順はファイルの順で、ファイルに無いものは登録順に後ろへ並ぶ
	/// @return 同名が既にあれば false(登録しない)
	template<typename T>
	bool AddZone(const std::string& name, const SpaceZoneLayout& defaultLayout = {}) {
		static_assert(std::is_base_of_v<IZoneEvent, T>, "T must derive from IZoneEvent");
		return AddZone(name, defaultLayout, []() -> std::unique_ptr<IZoneEvent> { return std::make_unique<T>(); });
	}
	bool AddZone(const std::string& name, const SpaceZoneLayout& defaultLayout, EventCreator creator);

	/// @brief イベントの更新 → クールダウン → Interact判定 → 破棄要求の処理 の順で行う。
	/// Interactしたフレームはイベントの生成と Initialize だけで、Update は次のフレームから
	void Update(float deltaTime, const SpaceInput& input);

	void Draw(DCC* dcc, const Camera* camera);
	/// @brief 実行中イベントのImGui
	void DrawImGui();
	/// @brief Editor(ImGuiWindowManagerに登録して使う。Begin/Endは呼び出し側)
	void DrawEditorImGui();
	/// @brief 選択中ゾーンの移動ギズモ。Displayの描画の後に呼ぶ
	void DrawGizmo(const Camera* camera);

	/// @brief 配置と見た目の設定を保存する
	void Save() const;

	/// @brief 実行中のイベントがプレイヤーの移動を止めているか
	bool TakesPlayerControl() const;
	bool IsEventRunning() const { return running_ != nullptr; }

	/// @brief 名前でゾーンのインスタンスを破壊する(フレームの最後に消える)。見つからなければ false
	bool DestroyZone(const std::string& name);
	/// @brief 破壊されたゾーンのインスタンスを作り直す(デバッグ用)
	void RespawnAll();

private:

	enum class ZoneState {
		Idle,		// 表示中、Interact待ち
		Running,	// イベント実行中
		Cooldown,	// 終了後、非表示・受付停止
	};

	/// @brief 登録されたゾーン(定義と配置)。インスタンスが破壊されても残る
	struct Entry {
		std::string name;
		SpaceZoneLayout defaultLayout;
		SpaceZoneLayout layout;
		EventCreator creator;
		uint32_t registrationOrder = 0;
	};

	/// @brief 実行時のゾーン
	struct Instance {
		Entry* entry = nullptr;
		ZoneState state = ZoneState::Idle;
		float cooldownTimer = 0.0f;
		std::unique_ptr<IZoneEvent> event;
		ZoneContext context;
		bool destroyRequested = false;
	};

	void Start(Instance& instance);
	void Finish(Instance& instance);
	void FlushDestroyed();
	void UpdateRenderer();

	Instance* FindInstance(const Entry* entry) const;
	Entry* FindEntry(const std::string& name) const;
	std::unique_ptr<Instance> MakeInstance(Entry* entry) const;

	/// @brief 読み込んだ配置を適用し、ファイルの順に並べ直す
	void ApplyLoadedLayouts();
	void SortEntriesByFileOrder();
	/// @brief origin_ から水平距離が近い順に並べる
	void SortEntriesByDistance();
	/// @brief コードに無いゾーンの配置(保存時に残すもの)
	std::vector<SpaceZoneLayoutFile::Entry> CollectUnusedLayouts() const;

	static const char* ToString(ZoneState state);

	ZoneContext baseContext_{};
	Vector3 origin_ = { 0.0f, 0.0f, 0.0f };

	// アドレスを固定するため unique_ptr で持つ(並べ替えてもインスタンスからの参照が切れない)
	std::vector<std::unique_ptr<Entry>> entries_;
	std::vector<std::unique_ptr<Instance>> instances_;
	// ファイルから読んだ配置。コードに無いゾーンの配置も保存時に書き戻すため保持する
	std::vector<SpaceZoneLayoutFile::Entry> loadedLayouts_;

	Instance* running_ = nullptr;
	Instance* candidate_ = nullptr;

	SpaceZoneRenderer renderer_;

	// ================- Editor -================
	int selected_ = -1;
	bool showGizmo_ = true;
	bool keepUnusedLayouts_ = true;
};
