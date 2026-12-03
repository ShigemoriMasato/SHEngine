#pragma once
#include <cstdint>
#include <cstddef>

namespace SHEngine {

	// @brief 音のカテゴリ。カテゴリごとに音量を一括で変えられる
	enum class SoundCategory : uint8_t {
		BGM,
		SE,
		Voice,

		Count
	};

	inline constexpr size_t kSoundCategoryCount = static_cast<size_t>(SoundCategory::Count);

	// @brief 再生時の設定。Sound側の音量・ピッチに掛け合わされる
	struct SoundPlayParam {
		bool loop = false;		///< trueで停止するまでループ再生
		float volume = 1.0f;	///< 音量倍率(1.0fで原音)
		float pitch = 1.0f;		///< ピッチ(再生速度)倍率。2.0fで1オクターブ上・長さ半分
	};

	// @brief 設定できるピッチ倍率の範囲。上限はSourceVoice作成時に確保する値で、大きいほどメモリを使う
	inline constexpr float kSoundMinPitch = 1.0f / 1024.0f; // XAUDIO2_MIN_FREQ_RATIO
	inline constexpr float kSoundMaxPitch = 4.0f;

	// @brief AudioEngineが管理するVoiceへの参照。Voiceが回収されると世代番号がずれて無効になる
	struct VoiceHandle {
		uint32_t index = UINT32_MAX;
		uint32_t generation = 0;

		bool IsNull() const { return index == UINT32_MAX; }
	};

} // namespace SHEngine
