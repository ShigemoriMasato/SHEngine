#pragma once
#include <xaudio2.h>
#include <memory>
#include <string>
#include <vector>

namespace SHEngine {

	/**
	 * @class AudioClip
	 * @brief デコード済みのPCMデータとフォーマットを保持する不変データ
	 *
	 * 再生中のVoiceがshared_ptrで保持するため、再生が終わるまでバッファは解放されない。
	 */
	class AudioClip {
	public:

		// @brief ファイルを読み込む。拡張子(.wav / .mp3)で読み込み方法を切り替える
		// @return 失敗時はnullptr
		static std::shared_ptr<AudioClip> Load(const std::string& filePath);

		AudioClip(const AudioClip&) = delete;
		AudioClip& operator=(const AudioClip&) = delete;

		const WAVEFORMATEX* GetFormat() const { return reinterpret_cast<const WAVEFORMATEX*>(format_.data()); }
		const std::vector<BYTE>& GetData() const { return data_; }
		const std::string& GetPath() const { return path_; }

	private:

		AudioClip() = default;

		bool LoadWAV();
		bool LoadMP3();

		// WAVEFORMATEXTENSIBLE等、WAVEFORMATEXより大きいフォーマットも扱えるようバイト列で持つ
		std::vector<BYTE> format_;
		std::vector<BYTE> data_;
		std::string path_;
	};

} // namespace SHEngine
