#pragma once
#include "Player.h"
#include "Rubble.h"
#include "Tuning.h"
#include "Tutorial.h"
#include "Walls.h"

namespace RubbleDash {

	struct Input {
		Vector2 move;				// x:右が正 y:上が正。長さ0~1
		bool shoot = false;			// 押した瞬間だけ true
		bool skipTutorial = false;	// 弾き飛ばされる所から始める
		float speedScale = 1.0f;	// 流れる速さの倍率
	};

	/// @brief Update で起きたこと。音・カメラ・粒の演出のきっかけに使う
	struct Events {
		int eaten = 0;				// 溜まった瓦礫の数
		int gain = 0;				// 壁を壊して増える数 (撃った分を引いた残り)
		float power = 0.0f;			// shot / impact の強さ (0~1)
		bool isShot = false;
		bool isImpact = false;		// 弾が壁に当たった
		bool isDrill = false;		// 赤い壁を1層掘った
		bool isDeflected = false;	// 量が足りず、赤い壁に弾かれた
		bool isCrash = false;		// 自分が壁にぶつかった
		bool isPassed = false;		// 壁を抜けた
		bool isFinished = false;	// 赤い壁を貫いた
		Vector3 position;			// impact / drill / crash の場所

		/// @brief 続けて起きたことを足し合わせる
		void Merge(const Events& other);
	};

	/// @brief 「突っ切る」の進行。更新の順番を決め、プレイヤー・壁・瓦礫をつなぐ。描画と音は持たない
	class Game {
	public:

		enum class Phase : uint32_t {
			Tutorial,
			Play,
			Clear,
		};

		/// @param seed 同じ値なら、同じ壁と瓦礫になる
		void Reset(uint32_t seed, bool withTutorial);
		const Events& Update(float deltaTime, const Input& input);

		const Tuning& GetTuning() const { return tuning_; }
		const Player& GetPlayer() const { return player_; }
		const Walls& GetWalls() const { return walls_; }
		const Rubble& GetRubble() const { return rubble_; }
		const Tutorial& GetTutorial() const { return tutorial_; }

		Phase GetPhase() const { return phase_; }
		float GetPhaseTime() const { return phaseTime_; }
		float GetSpeed() const { return speed_; }
		/// @brief 流れた距離の合計
		float GetTravel() const { return travel_; }
		/// @brief 続けて抜けた壁の数。ぶつかると減る
		int GetLevel() const { return level_; }
		int GetCrashCount() const { return crashCount_; }
		float GetPower() const { return rubble_.GetPower(tuning_); }
		/// @brief 赤い壁を貫くのに要る数 (掘った分だけ減る)
		int GetNeedMass() const;
		/// @brief 今撃ったときに開く穴の半径
		float GetHoleRadius(bool isBoss) const { return CalcHoleRadius(GetPower(), isBoss); }
		/// @brief 次にぶつかる壁。無ければ nullptr
		const Wall* GetNextWall() const;

	private:

		void UpdateTutorial(float deltaTime, const Input& input);
		void UpdateShot(float deltaTime);
		void UpdateDrill(float deltaTime);
		void UpdateWalls(float flow);
		void Shoot();
		void HitWall(Wall& wall, const Shot& shot);
		void Crash(Wall& wall);
		void Fling();
		float CalcSpeed(const Input& input) const;
		float CalcHoleRadius(float power, bool isBoss) const;
		Vector2 GetPlayerXY() const { return { player_.GetPosition().x, player_.GetPosition().y }; }

		Tuning tuning_;
		Random random_;

		Player player_;
		Walls walls_;
		Rubble rubble_;
		Tutorial tutorial_;

		Phase phase_ = Phase::Play;
		float phaseTime_ = 0.0f;
		float speed_ = 0.0f;
		float travel_ = 0.0f;
		float stall_ = 0.0f;		// ぶつかって遅くなっている強さ (1 → 0)
		float bounce_ = 0.0f;		// 赤い壁に弾かれている速さ
		int level_ = 0;
		int crashCount_ = 0;
		bool crashedHere_ = false;	// いま通り抜けている壁にぶつかったか

		Events events_;
	};
}
