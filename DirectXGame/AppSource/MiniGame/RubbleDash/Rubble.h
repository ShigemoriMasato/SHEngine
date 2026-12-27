#pragma once
#include "Tuning.h"
#include <Utility/Vector.h>
#include <optional>
#include <vector>

namespace RubbleDash {

	/// @brief 漂っている金色の瓦礫
	struct Loose {
		Vector3 position;
		float size = 0.4f;
		float seed = 0.0f;
		uint32_t eatenCount = 0;	// 拾われた回数。見た目の粒が、拾われたことに気付くために使う
	};

	/// @brief 撃った瓦礫の塊
	struct Shot {
		Vector3 position;
		float power = 0.0f;
		float mass = 0.0f;
		float travelled = 0.0f;
	};

	/// @brief 瓦礫の計算。漂う瓦礫、溜めた量、撃った塊、壁から戻ってくる破片を持つ。壁のことは知らない
	class Rubble {
	public:

		void Reset(const Tuning& tuning, Random& random);
		/// @brief 溜めた量を最初に戻し、漂う瓦礫を並べ直す
		/// @param travel 流れた距離の合計。瓦礫の帯の形を決める
		void Restart(float travel, const Tuning& tuning, Random& random);

		// ================- 集める -================

		/// @param flow このフレームに世界が手前へ流れた距離
		/// @param travel 流れた距離の合計 (flow を含む)
		/// @param canEat false なら拾わない
		/// @return 拾った数
		int UpdateLoose(float flow, float travel, const Vector3& player, bool canEat, const Tuning& tuning, Random& random);
		/// @brief 壁の破片を、少し散ってからプレイヤーへ集める
		/// @param total 全部集まったときに増える量
		void AbsorbFromWall(const std::vector<Vector3>& positions, const Vector2& center, float total, Random& random);
		/// @brief 赤い壁に弾かれたときの、かけらを出す
		void AbsorbChips(const Vector3& player, const Tuning& tuning, Random& random);
		/// @return プレイヤーに届いた数
		int UpdateFragments(float deltaTime, float flow, const Vector3& player);
		bool HasFragments() const { return !fragments_.empty(); }

		void AddMass(float mass) { mass_ += mass; }
		/// @brief 溜めた瓦礫を失う
		/// @param keep 手元に残る割合
		void Lose(float keep) { mass_ *= keep; }
		void ClearFragments() { fragments_.clear(); }

		// ================- 撃つ -================

		bool CanShoot(const Tuning& tuning) const { return !shot_ && mass_ >= tuning.minMass; }
		/// @brief 溜めた瓦礫を全部撃つ
		const Shot& Shoot(const Vector3& player, const Tuning& tuning);
		std::optional<Shot>& GetShot() { return shot_; }
		const std::optional<Shot>& GetShot() const { return shot_; }

		// ================- 取得 -================

		/// @brief 漂う瓦礫の帯が、奥行き z で通っている所
		static Vector3 GetTrail(float z, float travel);

		const std::vector<Loose>& GetLoose() const { return loose_; }
		/// @brief 溜めた数
		int GetMass() const { return int(mass_ + 0.5f); }
		float GetRawMass() const { return mass_; }
		/// @brief 溜めた量の割合 (0~1)
		float GetPower(const Tuning& tuning) const { return std::min(mass_ / tuning.fullMass, 1.0f); }

	private:

		/// @brief 溜めた量に数えるための破片。見た目の粒は GPU 側が別に動かす
		struct Fragment {
			Vector3 position;
			Vector3 velocity;
			float time = 0.0f;
			float delay = 0.0f;		// 集まり始めるまでの時間
			float worth = 1.0f;		// 届いたときに増える量
		};

		static void Place(Loose& loose, float z, float travel, Random& random);

		std::vector<Loose> loose_;
		std::vector<Fragment> fragments_;
		std::optional<Shot> shot_;
		float mass_ = 0.0f;
	};
}
