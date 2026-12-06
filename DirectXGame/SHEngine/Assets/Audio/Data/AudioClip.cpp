#include "AudioClip.h"
#include <Utility/ConvertString.h>

#include <wrl.h>
#include <mfapi.h>
#include <mfidl.h>
#include <mfreadwrite.h>

#include <algorithm>
#include <cctype>
#include <cstring>
#include <filesystem>
#include <fstream>

using namespace SHEngine;
using Microsoft::WRL::ComPtr;

namespace {

	struct ChunkHeader {
		char id[4];
		uint32_t size;
	};

	bool IsChunk(const ChunkHeader& chunk, const char* id) {
		return std::strncmp(chunk.id, id, 4) == 0;
	}

} // namespace

std::shared_ptr<AudioClip> AudioClip::Load(const std::string& filePath) {
	std::shared_ptr<AudioClip> clip(new AudioClip());
	clip->path_ = filePath;

	std::string extension = std::filesystem::path(filePath).extension().string();
	std::transform(extension.begin(), extension.end(), extension.begin(),
		[](unsigned char c) { return static_cast<char>(std::tolower(c)); });

	bool succeeded = false;
	if (extension == ".wav") {
		succeeded = clip->LoadWAV();
	} else if (extension == ".mp3") {
		succeeded = clip->LoadMP3();
	}

	if (!succeeded || clip->data_.empty() || clip->format_.size() < sizeof(WAVEFORMATEX)) {
		return nullptr;
	}
	return clip;
}

bool AudioClip::LoadWAV() {
	std::ifstream file(path_, std::ios_base::binary);
	if (!file.is_open()) {
		return false;
	}

	// RIFFヘッダ
	ChunkHeader riff{};
	char type[4]{};
	file.read(reinterpret_cast<char*>(&riff), sizeof(riff));
	file.read(type, sizeof(type));
	if (!file || !IsChunk(riff, "RIFF") || std::strncmp(type, "WAVE", 4) != 0) {
		return false;
	}

	bool foundFormat = false;
	bool foundData = false;

	// fmt / data 以外のチャンク(JUNK, LIST等)は読み飛ばす
	ChunkHeader chunk{};
	while (!(foundFormat && foundData) && file.read(reinterpret_cast<char*>(&chunk), sizeof(chunk))) {
		if (IsChunk(chunk, "fmt ")) {
			// PCMの16バイトfmtはcbSizeを持たないので、最低でもWAVEFORMATEX分を0埋めで確保する
			format_.assign((std::max)(static_cast<size_t>(chunk.size), sizeof(WAVEFORMATEX)), 0);
			file.read(reinterpret_cast<char*>(format_.data()), chunk.size);
			foundFormat = static_cast<bool>(file);
		} else if (IsChunk(chunk, "data")) {
			data_.resize(chunk.size);
			file.read(reinterpret_cast<char*>(data_.data()), chunk.size);
			foundData = static_cast<bool>(file);
		} else {
			file.seekg(chunk.size, std::ios_base::cur);
		}

		// チャンクは2バイト境界に揃えられる
		if (chunk.size % 2 == 1) {
			file.seekg(1, std::ios_base::cur);
		}
	}

	return foundFormat && foundData;
}

bool AudioClip::LoadMP3() {
	std::wstring path = ConvertString(path_);

	ComPtr<IMFSourceReader> reader;
	if (FAILED(MFCreateSourceReaderFromURL(path.c_str(), nullptr, &reader))) {
		return false;
	}

	// PCMへデコードさせる
	ComPtr<IMFMediaType> requestType;
	if (FAILED(MFCreateMediaType(&requestType))) {
		return false;
	}
	requestType->SetGUID(MF_MT_MAJOR_TYPE, MFMediaType_Audio);
	requestType->SetGUID(MF_MT_SUBTYPE, MFAudioFormat_PCM);
	const DWORD streamIndex = static_cast<DWORD>(MF_SOURCE_READER_FIRST_AUDIO_STREAM);
	if (FAILED(reader->SetCurrentMediaType(streamIndex, nullptr, requestType.Get()))) {
		return false;
	}

	ComPtr<IMFMediaType> currentType;
	if (FAILED(reader->GetCurrentMediaType(streamIndex, &currentType))) {
		return false;
	}

	WAVEFORMATEX* waveFormat = nullptr;
	UINT32 formatSize = 0;
	if (FAILED(MFCreateWaveFormatExFromMFMediaType(currentType.Get(), &waveFormat, &formatSize))) {
		return false;
	}
	const BYTE* formatBytes = reinterpret_cast<const BYTE*>(waveFormat);
	format_.assign(formatBytes, formatBytes + formatSize);
	CoTaskMemFree(waveFormat);

	while (true) {
		ComPtr<IMFSample> sample;
		DWORD flags = 0;
		if (FAILED(reader->ReadSample(streamIndex, 0, nullptr, &flags, nullptr, &sample))) {
			return false;
		}
		if (flags & MF_SOURCE_READERF_ENDOFSTREAM) {
			break;
		}
		if (!sample) {
			continue;
		}

		ComPtr<IMFMediaBuffer> buffer;
		if (FAILED(sample->ConvertToContiguousBuffer(&buffer))) {
			return false;
		}

		BYTE* bytes = nullptr;
		DWORD length = 0;
		if (SUCCEEDED(buffer->Lock(&bytes, nullptr, &length))) {
			data_.insert(data_.end(), bytes, bytes + length);
			buffer->Unlock();
		}
	}

	return true;
}
