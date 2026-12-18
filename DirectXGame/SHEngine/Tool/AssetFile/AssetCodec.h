#pragma once
#include <cstdint>
#include <vector>

namespace SHEngine {

	/**
	 * @brief 素材を、そのままでは開けない形(.dat)に変換する
	 *
	 * 1バイトごとに違う乱数でXORし、乱数で決めた位置に無意味なバイト(ノイズ)を挟む。
	 * 乱数の種は中身のハッシュ値なので、同じ中身なら必ず同じ.datになる。
	 * 元に戻す処理も公開されているため、暗号ではない。素材をそのまま置かないためのもの。
	 *
	 * 形式: "SHA2", uint64 元のサイズ, uint64 元のハッシュ値(乱数の種), 変換したデータ
	 */
	namespace AssetCodec {

		std::vector<uint8_t> Encode(const std::vector<uint8_t>& original);

		// @return 形式が違う、または壊れていたらfalse
		bool Decode(const std::vector<uint8_t>& encoded, std::vector<uint8_t>& out);

		// @brief encoded が original を変換したものか。先頭の情報だけで判断する
		bool IsEncodedFrom(const std::vector<uint8_t>& encoded, const std::vector<uint8_t>& original);

	} // namespace AssetCodec

} // namespace SHEngine
