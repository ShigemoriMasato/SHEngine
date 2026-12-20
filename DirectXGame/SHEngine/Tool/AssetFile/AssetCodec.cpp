#include "AssetCodec.h"

#include <cstring>

namespace {

	struct Header {
		char magic[4] = { 'S', 'H', 'A', '2' };
		uint64_t size = 0;
		uint64_t hash = 0;
	};
	constexpr size_t kHeaderSize = sizeof(Header::magic) + sizeof(Header::size) + sizeof(Header::hash);

	// @brief 乱数(SplitMix64)。環境が変わっても同じ種から同じ列が出るよう、標準の分布は使わない
	class Random {
	public:
		explicit Random(uint64_t seed) : state_(seed) {}

		uint8_t Next() {
			if (remaining_ == 0) {
				Generate();
			}
			const uint8_t result = static_cast<uint8_t>(value_);
			value_ >>= 8;
			remaining_--;
			return result;
		}

		// @brief 次にノイズを挟むか(1/8の確率)
		bool IsNoiseNext() { return Next() % 8 == 0; }

	private:
		// @brief 8バイトずつ作り、Nextで1バイトずつ配る
		void Generate() {
			state_ += 0x9e3779b97f4a7c15ull;
			uint64_t z = state_;
			z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ull;
			z = (z ^ (z >> 27)) * 0x94d049bb133111ebull;
			value_ = z ^ (z >> 31);
			remaining_ = 8;
		}

		uint64_t state_;
		uint64_t value_ = 0;
		uint32_t remaining_ = 0;
	};

	// @brief FNV-1a
	uint64_t CalcHash(const std::vector<uint8_t>& bytes) {
		uint64_t hash = 14695981039346656037ull;
		const uint8_t* data = bytes.data();
		for (size_t i = 0, size = bytes.size(); i < size; i++) {
			hash = (hash ^ data[i]) * 1099511628211ull;
		}
		return hash;
	}

	bool ReadHeader(const std::vector<uint8_t>& encoded, Header& out) {
		if (encoded.size() < kHeaderSize || std::memcmp(encoded.data(), out.magic, sizeof(out.magic)) != 0) {
			return false;
		}
		std::memcpy(&out.size, encoded.data() + 4, sizeof(out.size));
		std::memcpy(&out.hash, encoded.data() + 12, sizeof(out.hash));
		return true;
	}

} // namespace

namespace SHEngine::AssetCodec {

	std::vector<uint8_t> Encode(const std::vector<uint8_t>& original) {
		Header header;
		header.size = original.size();
		header.hash = CalcHash(original);

		// すべてのバイトにノイズが付いた場合の大きさを確保しておき、最後に縮める
		std::vector<uint8_t> out(kHeaderSize + original.size() * 2);
		std::memcpy(out.data(), header.magic, sizeof(header.magic));
		std::memcpy(out.data() + 4, &header.size, sizeof(header.size));
		std::memcpy(out.data() + 12, &header.hash, sizeof(header.hash));

		// Debugビルドでも遅くならないよう、ポインタで書き込む
		Random random(header.hash);
		const uint8_t* source = original.data();
		uint8_t* destination = out.data() + kHeaderSize;
		for (size_t i = 0, size = original.size(); i < size; i++) {
			if (random.IsNoiseNext()) {
				*destination++ = random.Next();
			}
			*destination++ = static_cast<uint8_t>(source[i] ^ random.Next());
		}
		out.resize(static_cast<size_t>(destination - out.data()));
		return out;
	}

	bool Decode(const std::vector<uint8_t>& encoded, std::vector<uint8_t>& out) {
		out.clear();
		Header header;
		if (!ReadHeader(encoded, header) || header.size > encoded.size() - kHeaderSize) {
			return false;
		}
		out.resize(static_cast<size_t>(header.size));

		// Encodeと同じ順番で乱数を引き、ノイズは読み飛ばす
		Random random(header.hash);
		const uint8_t* source = encoded.data() + kHeaderSize;
		const uint8_t* sourceEnd = encoded.data() + encoded.size();
		uint8_t* destination = out.data();
		for (size_t i = 0, size = out.size(); i < size; i++) {
			if (random.IsNoiseNext()) {
				random.Next();
				source++;
			}
			if (source >= sourceEnd) {
				return false;
			}
			destination[i] = static_cast<uint8_t>(*source++ ^ random.Next());
		}
		return source == sourceEnd && CalcHash(out) == header.hash;
	}

	bool IsEncodedFrom(const std::vector<uint8_t>& encoded, const std::vector<uint8_t>& original) {
		Header header;
		return ReadHeader(encoded, header) && header.size == original.size() && header.hash == CalcHash(original);
	}

} // namespace SHEngine::AssetCodec
