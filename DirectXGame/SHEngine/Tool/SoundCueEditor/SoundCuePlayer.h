#pragma once
#include "Data/SoundCueAsset.h"
#include <Assets/Audio/Sound.h>
#include <map>
#include <string>

/// @brief SoundCueAsset を鳴らす。時刻は自分で進めず、演出の時刻(アニメーションの時刻など)を外から受け取る。
/// エディタ・ImGui が無くても動く。
///
/// @code
/// player.Reset();                          // 演出を始めたとき
/// player.Update(whale.GetTime());          // 毎フレーム。前のフレームとの間にあるキューが鳴る
/// player.Seek(time);                       // スライダーで動かしたときなど。鳴らさない
/// @endcode
class SoundCuePlayer {
public:

	/// @brief Compiled/Binary/SoundCueEditor/<category>/<item>.bin を読み込む
	bool Load(const std::string& categoryName, const std::string& itemName);
	/// @brief キューを差し替える。音は、増えたものだけ読み込み、使わなくなったものを放す
	void SetAsset(const SoundCueAsset& asset);
	const SoundCueAsset& GetAsset() const { return asset_; }

	/// @brief 始まる前に戻す。次の Update で 0 秒ちょうどのキューも鳴る
	void Reset() { time_ = kBeforeStart; }
	/// @brief 鳴らさずに時刻だけ動かす
	void Seek(float time) { time_ = time; }
	/// @brief 前の時刻から time までの間にあるキューを鳴らし、時刻を time にする
	void Update(float time);

	float GetTime() const { return time_; }

private:

	/// @brief 0 秒のキューも「またいだ」と言えるように、0 より少し前から始める
	static constexpr float kBeforeStart = -1.0f;

	void Fire(const SoundCue& cue) const;

	SoundCueAsset asset_;
	std::map<std::string, SHEngine::Sound> sounds_;	// パス -> 音
	float time_ = kBeforeStart;
};
