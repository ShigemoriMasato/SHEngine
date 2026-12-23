#pragma once
#include <cstdint>
#include <string>
#include <vector>

// ImGui に依存しない、音を鳴らすタイミングのデータ層。ゲーム本体(リリースビルド)からも使う。

/// @brief 決めた時刻に鳴らす音1つ
struct SoundCue {
	float time = 0.0f;			// 鳴らす時刻 [s]。演出の時刻で、実時間ではない
	std::string soundPath;		// Sound に渡すパス ("SE/WallBreak.mp3" など)
	float volume = 1.0f;
	float pitch = 1.0f;

	uint32_t id = 0;			// エディタで選ぶための番号。保存しない

	/// @brief id は比べない
	bool operator==(const SoundCue& other) const;
};

/// @brief アイテム1つ分のデータ。キューを時刻順に持つ
class SoundCueAsset {
public:

	static constexpr uint32_t kNoId = UINT32_MAX;

	/// @brief 全体の長さ [s]。エディタのタイムラインの長さ
	float duration = 10.0f;

	const std::vector<SoundCue>& GetCues() const { return cues_; }
	std::vector<SoundCue>& GetCues() { return cues_; }

	/// @brief キューを追加する。id はここで振る
	/// @return 追加したキューの id
	uint32_t AddCue(const SoundCue& cue);
	/// @brief id のキューを消す。無ければ false
	bool RemoveCue(uint32_t id);
	/// @brief id のキューを探す。無ければ nullptr
	SoundCue* FindCue(uint32_t id);
	const SoundCue* FindCue(uint32_t id) const;

	/// @brief キューを時刻順に並べ、duration を最後のキー以上にする
	void Sort();

	/// @brief キューで使っている音のパス(重なりなし)
	std::vector<std::string> GetSoundPaths() const;

	bool operator==(const SoundCueAsset& other) const;

private:

	std::vector<SoundCue> cues_;
	uint32_t nextId_ = 0;
};
