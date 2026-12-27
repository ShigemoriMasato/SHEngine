#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>

// 「突っ切る」: 瓦礫を集め、撃って壁に穴を開け、奥の赤い壁を貫くミニゲーム
//
// 座標: 自分はいつも z = 0 に居て、世界の方が手前(-Z)へ流れてくる。x = 横、y = 高さ
namespace RubbleDash {

	/// @brief 遊びの調整値。ここだけ触れば手触りが変わる
	struct Tuning {
		// ---- 飛ぶ ----
		float halfWidth = 17.0f;		// 動ける範囲
		float floor = 1.6f;
		float ceiling = 18.0f;
		float moveSpeed = 24.0f;
		float moveSharpness = 10.0f;
		float speed = 44.0f;			// 最初の速さ [m/s]
		float speedPerWall = 5.0f;		// 壁を抜けるたびに速くなる量
		int crashLevels = 3;			// ぶつかると、壁この枚数ぶん遅くなる
		float stallSpeed = 0.22f;		// ぶつかった直後の速さの割合
		float stallSeconds = 1.1f;		// 元の速さに戻るまで

		// ---- 瓦礫 ----
		int looseCount = 900;			// 漂っている瓦礫
		float looseLength = 260.0f;
		float magnet = 3.4f;			// 吸い寄せる半径
		float magnetGrow = 2.6f;		// 満タンのとき増える半径
		float fullMass = 7000.0f;		// 満タンになる数。これだけあれば、赤い壁を一度で貫ける
		float startMass = 60.0f;		// 最初から持っている数

		// ---- 撃つ ----
		float minMass = 25.0f;			// これより少ないと撃てない
		float shotSpeed = 230.0f;
		float shotRange = 460.0f;		// 次の壁まで必ず届く長さ
		float gainPerBlock = 0.3f;		// 壁を1マス壊すごとに増える量 (撃った分が戻るのとは別)
		float holeRadius = 2.6f;		// 開く穴の半径 = holeRadius + holeGrow * √溜め
		float holeGrow = 7.4f;
		float bossHoleScale = 1.7f;
		float bossHoleMin = 8.0f;		// 赤い壁の穴は、カメラも通れるように、これより小さくしない
		float drillSeconds = 0.055f;	// 赤い壁を1層掘るのにかかる時間

		// ---- 壁 ----
		int wallCount = 14;
		float firstWall = 190.0f;
		float wallGap = 140.0f;
		float wallGapGrow = 7.0f;		// 速くなる分、間も広げる
		float bossGap = 420.0f;
		float bossSpeed = 70.0f;		// 赤い壁の前での速さ (撃ち込む時間を作る)
		int bossLayers = 12;
		float bossDepth = 7.0f;			// 1層の厚み
		int bossChips = 200;			// 赤い壁に弾かれたとき、飛び散って手に入るかけら
		float bossChipLayers = 2.0f;	// そのかけら全部で、何層分になるか
		float bossBounce = 640.0f;		// 赤い壁に弾かれる勢い
		float bodyRadius = 0.9f;		// ぶつかる大きさ
		float crashKeep = 0.5f;			// ぶつかったときに、手元に残る割合
		float crashRadius = 5.0f;		// ぶつかったときに崩れる半径

		// ---- チュートリアル ----
		int lessonMass = 250;			// ここまで集めたら青い壁が出てくる
		float lessonWall = 230.0f;		// その壁が出てくる距離
		float lessonBossGap = 330.0f;	// その壁から赤い壁までの距離
		float lessonWait = 45.0f;		// 撃つまで、この距離で待つ
	};

	/// @brief 種から同じ並びを出す乱数。同じ種なら、同じ壁と瓦礫になる
	class Random {
	public:
		void Seed(uint32_t seed) { state_ = seed * 7919u + 17u; }
		/// @return 0 以上 1 未満
		float Next() {
			state_ ^= state_ << 13;
			state_ ^= state_ >> 17;
			state_ ^= state_ << 5;
			return float(state_ >> 8) / 16777216.0f;
		}
		float Range(float min, float max) { return min + (max - min) * Next(); }

	private:
		uint32_t state_ = 1;
	};

	/// @brief value が from ~ to を動く間に、0 から 1 へなめらかに変わる
	inline float Smooth(float from, float to, float value) {
		const float t = std::clamp((value - from) / (to - from), 0.0f, 1.0f);
		return t * t * (3.0f - 2.0f * t);
	}
}
