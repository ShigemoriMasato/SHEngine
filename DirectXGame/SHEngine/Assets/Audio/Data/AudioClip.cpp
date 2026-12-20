#include "AudioClip.h"

#include <wrl.h>
#include <mfapi.h>
#include <mfidl.h>
#include <mfreadwrite.h>
#include <shlwapi.h>

#include <algorithm>
#include <cctype>
#include <cstring>

#pragma comment(lib, "shlwapi.lib")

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

std::shared_ptr<AudioClip> AudioClip::Load(const std::string& filePath, const std::vector<uint8_t>& file) {
	std::shared_ptr<AudioClip> clip = std::make_shared<AudioClip>(ConstructorKey());
	clip->path_ = filePath;

	const size_t dot = filePath.find_last_of('.');
	std::string extension = dot == std::string::npos ? "" : filePath.substr(dot);
	std::transform(extension.begin(), extension.end(), extension.begin(),
		[](unsigned char c) { return static_cast<char>(std::tolower(c)); });

	bool succeeded = false;
	if (extension == ".wav") {
		succeeded = clip->LoadWAV(file);
	} else if (extension == ".mp3") {
		succeeded = clip->LoadMP3(file);
	}

	if (!succeeded || clip->data_.empty() || clip->format_.size() < sizeof(WAVEFORMATEX)) {
		return nullptr;
	}
	return clip;
}

bool AudioClip::LoadWAV(const std::vector<uint8_t>& file) {
	size_t position = 0;
	auto read = [&](void* out, size_t size) {
		if (size > file.size() - position) {
			return false;
		}
		std::memcpy(out, file.data() + position, size);
		position += size;
		return true;
	};

	// RIFFヘッダ
	ChunkHeader riff{};
	char type[4]{};
	if (!read(&riff, sizeof(riff)) || !read(type, sizeof(type)) ||
		!IsChunk(riff, "RIFF") || std::strncmp(type, "WAVE", 4) != 0) {
		return false;
	}

	bool foundFormat = false;
	bool foundData = false;

	// fmt / data 以外のチャンク(JUNK, LIST等)は読み飛ばす
	ChunkHeader chunk{};
	while (!(foundFormat && foundData) && read(&chunk, sizeof(chunk))) {
		if (chunk.size > file.size() - position) {
			return false;
		}
		const uint8_t* body = file.data() + position;
		if (IsChunk(chunk, "fmt ")) {
			// PCMの16バイトfmtはcbSizeを持たないので、最低でもWAVEFORMATEX分を0埋めで確保する
			format_.assign((std::max)(static_cast<size_t>(chunk.size), sizeof(WAVEFORMATEX)), 0);
			std::memcpy(format_.data(), body, chunk.size);
			foundFormat = true;
		} else if (IsChunk(chunk, "data")) {
			data_.assign(body, body + chunk.size);
			foundData = true;
		}

		// チャンクは2バイト境界に揃えられる
		position = (std::min)(position + chunk.size + chunk.size % 2, file.size());
	}

	return foundFormat && foundData;
}

bool AudioClip::LoadMP3(const std::vector<uint8_t>& file) {
	// メモリ上のデータをMediaFoundationに読ませる(SHCreateMemStreamは内容をコピーする)
	ComPtr<IStream> stream;
	stream.Attach(SHCreateMemStream(file.data(), static_cast<UINT>(file.size())));
	ComPtr<IMFByteStream> byteStream;
	if (!stream || FAILED(MFCreateMFByteStreamOnStream(stream.Get(), &byteStream))) {
		return false;
	}

	// 拡張子から判断できないので、MP3であることを伝える
	ComPtr<IMFAttributes> attributes;
	if (SUCCEEDED(byteStream.As(&attributes))) {
		attributes->SetString(MF_BYTESTREAM_CONTENT_TYPE, L"audio/mpeg");
	}

	ComPtr<IMFSourceReader> reader;
	if (FAILED(MFCreateSourceReaderFromByteStream(byteStream.Get(), nullptr, &reader))) {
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
