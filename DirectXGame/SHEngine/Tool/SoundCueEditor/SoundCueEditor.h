#pragma once
#include "Data/SoundCueAsset.h"
#include "SoundCuePlayer.h"
#include <deque>
#include <string>
#include <vector>

/// @brief ImGui で SoundCueAsset を編集するエディタ。
/// Compiled/Binary/SoundCueEditor/<カテゴリー名>/ の .bin をアイテムとして一覧表示・編集・保存する。
///
/// 時刻は2通り:
///   - 外の時刻 : 毎フレーム SetExternalTime を呼ぶと、再生位置がその時刻に付いていく (音は外の SoundCuePlayer が鳴らす)。
///                タイムラインを押すと RequestSeek に積まれるので、外が ConsumeSeekRequest で受け取って時刻を動かす
///   - 試し再生 : 外の時刻が来ていない間は、エディタの再生ボタンで自分の時刻を進め、自分で音を鳴らす
///
/// 状態は enum で持たない。選択とドラッグは「キューの id (無ければ SoundCueAsset::kNoId)」で持つ
class SoundCueEditor {
public:

	explicit SoundCueEditor(const std::string& categoryName);
	~SoundCueEditor();

	SoundCueEditor(const SoundCueEditor&) = delete;
	SoundCueEditor& operator=(const SoundCueEditor&) = delete;

	/// @brief 試し再生・Undo の確定。ウィンドウの開閉に関係なく毎フレーム呼ぶ
	void Update(float deltaTime);

	/// @brief ウィンドウの中身を描く(Begin/End は呼ばない)
	void DrawImGui();
	/// @brief 単独のウィンドウとして描く
	void DrawWindow();

	/// @brief 名前のアイテムが無ければ、空のアイテムを(未保存で)作って選ぶ
	void EnsureItem(const std::string& itemName);
	/// @brief 編集中のアセット(無ければ nullptr)
	const SoundCueAsset* GetAsset(const std::string& itemName) const;

	/// @brief このフレームの外の時刻。Update の後に呼ぶ。呼んだフレームだけ有効 (次の Update で忘れる)
	void SetExternalTime(float time);
	/// @brief タイムラインの長さの目安 (アニメーションの長さなど)。アセットの長さより長ければこちらを使う
	void SetDurationHint(float duration) { durationHint_ = duration; }
	/// @brief タイムラインで時刻が選ばれたら true を返し、その時刻を渡す (1回だけ)
	bool ConsumeSeekRequest(float& outTime);

	bool SaveSelected();
	void SaveAll();

private:

	struct Item {
		std::string name;
		std::string savedName;		// ディスク上のファイル名(未保存なら空)
		SoundCueAsset asset;
		SoundCueAsset savedAsset;	// 最後に保存した内容(変更があるか調べる用)
		SoundCueAsset committed;	// Undo の基準。最後に確定した内容
		std::deque<SoundCueAsset> undo;
		std::deque<SoundCueAsset> redo;

		bool IsDirty() const { return name != savedName || !(asset == savedAsset); }
	};

	// ---- ファイル ----
	void LoadAll();
	bool SaveItem(Item& item);
	void RefreshSoundFiles();
	void SetStatus(const std::string& message);

	// ---- アイテム ----
	Item* GetSelectedItem();
	int FindItem(const std::string& name) const;
	void SelectItem(int index);
	std::string MakeUniqueName(const std::string& baseName) const;

	// ---- Undo / Redo ----
	void CommitIfChanged(Item& item);
	void Undo(Item& item);
	void Redo(Item& item);

	// ---- 時刻 ----
	/// @note GetCurrentTime は Windows のマクロと名前がぶつかるので使わない
	float GetPlayheadTime() const;
	float GetTimelineLength(const Item& item) const;
	/// @brief 外の時刻があれば RequestSeek、無ければ自分の時刻を動かす
	void SeekTo(float time);
	void UpdatePreview(float deltaTime);
	void StopPreview();

	// ---- ImGui ----
	void DrawToolbar(Item* item);
	void DrawPlayback(Item& item);
	void DrawTimeline(Item& item);
	void DrawCueList(Item& item);
	void DrawCueInspector(Item& item);
	void AddCueAt(Item& item, float time);

	std::string categoryName_;
	std::vector<Item> items_;
	int selectedItem_ = -1;

	uint32_t selectedCueId_ = SoundCueAsset::kNoId;
	uint32_t draggingCueId_ = SoundCueAsset::kNoId;
	bool isScrubbing_ = false;		// タイムラインの空いている所を押したまま動かしている

	// 外の時刻
	bool hasExternalTime_ = false;
	float externalTime_ = 0.0f;
	float durationHint_ = 0.0f;
	bool hasSeekRequest_ = false;
	float seekRequestTime_ = 0.0f;

	// 試し再生
	SoundCuePlayer preview_;
	bool isPreviewPlaying_ = false;
	float previewTime_ = 0.0f;

	// 音のファイル ("SE/WallBreak.mp3" の形)
	std::vector<std::string> soundFiles_;

	// UI 入力
	char newItemName_[128] = "NewSoundCue";
	std::string statusMessage_;
	float statusTimer_ = 0.0f;

	static constexpr size_t kMaxUndo = 100;
};
