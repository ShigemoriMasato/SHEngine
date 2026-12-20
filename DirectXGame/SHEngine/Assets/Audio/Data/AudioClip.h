#pragma once
#include <xaudio2.h>
#include <cstdint>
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

		class ConstructorKey {
			friend class AudioClip;
			ConstructorKey() = default;
		};

	public:

		AudioClip(const ConstructorKey&) {}

		// @brief メモリ上の音声ファイルをデコードする。拡張子(.wav / .mp3)で方法を切り替える
		// @param filePath 拡張子の判別とログ用。ここからは読み込まない
		// @param file ファイルの中身
		// @return 失敗時はnullptr
		static std::shared_ptr<AudioClip> Load(const std::string& filePath, const std::vector<uint8_t>& file);

		AudioClip(const AudioClip&) = delete;
		AudioClip& operator=(const AudioClip&) = delete;

		const WAVEFORMATEX* GetFormat() const { return reinterpret_cast<const WAVEFORMATEX*>(format_.data()); }
		const std::vector<BYTE>& GetData() const { return data_; }
		const std::string& GetPath() const { return path_; }

	private:

		bool LoadWAV(const std::vector<uint8_t>& file);
		bool LoadMP3(const std::vector<uint8_t>& file);

		// WAVEFORMATEXTENSIBLE等、WAVEFORMATEXより大きいフォーマットも扱えるようバイト列で持つ
		std::vector<BYTE> format_;
		std::vector<BYTE> data_;
		std::string path_;
	};

} // namespace SHEngine
