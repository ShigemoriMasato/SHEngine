#pragma once
#include "Tuning.h"

namespace RubbleDash {

	/// @brief チュートリアルの進み具合。今の状況を受け取り、どの速さで進むかと、次に起きることを決める
	class Tutorial {
	public:

		enum class Step {
			Collect,	// 瓦礫を集める
			Shoot,		// 青い壁を撃って抜ける。撃つまで壁の手前で待つ
			Look,		// 赤い壁の厚みを横から見せる (操作できない)
			Charge,		// 赤い壁へ突っ込む
			Flung,		// 弾き飛ばされている (操作できない)
			Done,		// 終わっている (本編)
		};

		struct Situation {
			int mass = 0;
			float wallZ = 0.0f;			// 青い壁の手前の面
			float wallEnd = 0.0f;		// 青い壁の奥の面
			bool isWallOpen = false;	// 今の場所で、青い壁を通り抜けられるか
			float bossZ = 0.0f;
			float bossTouchZ = 0.0f;	// 赤い壁がここまで来たら、ぶつかる
		};

		struct Order {
			float speed = 0.0f;
			bool movesWalls = true;		// false なら、瓦礫だけが流れる
			bool isWallPassed = false;	// 青い壁を抜けた
			bool shouldFling = false;	// 赤い壁にぶつかった
			bool isFinished = false;	// 本編を始める
		};

		/// @param bossHome 本編での赤い壁の場所。弾き飛ばされると、ここへ戻る
		void Start(float bossHome);
		void Skip() { step_ = Step::Done; }

		Order Update(float deltaTime, const Situation& situation, const Tuning& tuning);
		/// @brief 赤い壁に弾き飛ばされ始める
		void Fling(float bossZ);

		Step GetStep() const { return step_; }
		bool IsActive() const { return step_ != Step::Done; }
		bool CanMove() const { return step_ != Step::Look && step_ != Step::Flung; }
		bool CanShoot() const { return step_ == Step::Shoot || step_ == Step::Charge || step_ == Step::Done; }
		float GetBossHome() const { return bossHome_; }

		/// @brief 弾き飛ばされてからの割合 (0~1)。本編では 1
		float GetReturn() const;
		/// @brief 赤い壁を横から見せている割合 (1 = 横、0 = いつもの視点)
		float GetSideView() const;
		/// @brief 青い壁が組み上がった割合 (0~1)
		float GetWallRise() const;

	private:

		void SetStep(Step step);
		float GetFlungSpeed(float deltaTime) const;

		Step step_ = Step::Done;
		float time_ = 0.0f;			// 今の段階に入ってからの秒数
		float bossHome_ = 0.0f;
		float returnLength_ = 0.0f;	// 弾き飛ばされて戻る距離
	};
}
