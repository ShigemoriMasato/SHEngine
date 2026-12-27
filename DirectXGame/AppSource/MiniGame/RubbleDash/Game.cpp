#include "Game.h"

namespace RubbleDash {

	namespace {
		constexpr float kMaxDeltaTime = 1.0f / 30.0f;
		constexpr float kStunnedStall = 0.45f;		// stall がこれより大きい間は、弾かれて動けない見た目にする
		constexpr float kStunnedBounce = 60.0f;
		constexpr float kPierceSpeed = 110.0f;		// 赤い壁のトンネルを抜ける速さ
		constexpr float kDigPullDistance = 60.0f;	// 掘った穴へ引き寄せ始める距離
	}

	void Events::Merge(const Events& other) {
		eaten += other.eaten;
		gain += other.gain;
		if (other.isShot || other.isImpact) {
			power = other.power;
		}
		if (other.isImpact || other.isDrill || other.isCrash) {
			position = other.position;
		}
		isShot |= other.isShot;
		isImpact |= other.isImpact;
		isDrill |= other.isDrill;
		isDeflected |= other.isDeflected;
		isCrash |= other.isCrash;
		isPassed |= other.isPassed;
		isFinished |= other.isFinished;
	}

	void Game::Reset(uint32_t seed, bool withTutorial) {
		random_.Seed(seed);
		phase_ = withTutorial ? Phase::Tutorial : Phase::Play;
		phaseTime_ = 0.0f;
		speed_ = 0.0f;
		travel_ = 0.0f;
		stall_ = 0.0f;
		bounce_ = 0.0f;
		level_ = 0;
		crashCount_ = 0;
		crashedHere_ = false;
		events_ = {};

		player_.Reset();
		rubble_.Reset(tuning_, random_);
		walls_.Build(tuning_, random_);
		tutorial_.Skip();

		if (withTutorial) {
			// 赤い壁の手前まで世界ごとずらし、練習用の壁を足す。弾き飛ばされると、元の場所へ戻る
			const float home = walls_.GetBoss().z;
			walls_.Shift(tuning_.lessonWall + tuning_.lessonBossGap - home);
			walls_.AddLesson(tuning_.lessonWall);
			rubble_.Lose(0.0f);
			tutorial_.Start(home);
		}
	}

	const Events& Game::Update(float deltaTime, const Input& input) {
		events_ = {};
		if (deltaTime <= 0.0f || walls_.GetAll().empty()) {
			return events_;
		}
		deltaTime = std::min(deltaTime, kMaxDeltaTime);
		phaseTime_ += deltaTime;
		stall_ = std::max(stall_ - deltaTime / tuning_.stallSeconds, 0.0f);
		bounce_ *= std::exp(-2.6f * deltaTime);
		speed_ = CalcSpeed(input);

		player_.Update(deltaTime, tutorial_.CanMove() ? input.move : Vector2{}, tuning_);
		if (phase_ == Phase::Play && walls_.GetDug() > 0 && walls_.GetBoss().z < kDigPullDistance) {
			player_.PullTo(walls_.GetDigCenter(), deltaTime);
		}

		if (phase_ == Phase::Tutorial) {
			UpdateTutorial(deltaTime, input);
		} else {
			const float flow = speed_ * deltaTime;
			travel_ += flow;
			events_.eaten += rubble_.UpdateLoose(flow, travel_, player_.GetPosition(), phase_ != Phase::Clear, tuning_, random_);
			if (phase_ == Phase::Play && input.shoot && rubble_.CanShoot(tuning_)) {
				Shoot();
			}
			UpdateShot(deltaTime);
			UpdateDrill(deltaTime);
			UpdateWalls(flow);
			events_.eaten += rubble_.UpdateFragments(deltaTime, flow, player_.GetPosition());
		}

		player_.SetStunned(stall_ > kStunnedStall || bounce_ > kStunnedBounce || tutorial_.GetStep() == Tutorial::Step::Flung);
		return events_;
	}

	float Game::CalcSpeed(const Input& input) const {
		if (phase_ == Phase::Clear) {
			return 60.0f * std::exp(-phaseTime_ * 0.8f) + 6.0f;
		}
		const float full = tuning_.speed + tuning_.speedPerWall * float(level_);
		float cruise = full;
		if (walls_.IsPierced()) {
			cruise = std::max(full, kPierceSpeed);
		} else if (const Wall* next = GetNextWall(); next && next->isBoss) {
			const float nearness = 1.0f - Smooth(180.0f, 330.0f, next->z);
			cruise = full + (std::min(full, tuning_.bossSpeed) - full) * nearness;
		}
		const float slow = 1.0f - (1.0f - tuning_.stallSpeed) * stall_ * stall_;
		return cruise * input.speedScale * slow - bounce_;
	}

	void Game::UpdateTutorial(float deltaTime, const Input& input) {
		// 赤い壁の手前の面が、自分に触れる所
		const float touchZ = walls_.GetBoss().depth * 0.5f + tuning_.bodyRadius;
		if (input.skipTutorial && tutorial_.GetStep() != Tutorial::Step::Flung) {
			walls_.Shift(touchZ - walls_.GetBoss().z);
			Fling();
			speed_ = 0.0f;
			events_.eaten += rubble_.UpdateFragments(deltaTime, 0.0f, player_.GetPosition());
			return;
		}

		Tutorial::Situation situation;
		situation.mass = rubble_.GetMass();
		situation.bossZ = walls_.GetBoss().z;
		situation.bossTouchZ = touchZ;
		if (tutorial_.GetStep() == Tutorial::Step::Shoot) {
			const Wall& wall = walls_.GetAll().front();
			situation.wallZ = wall.z;
			situation.wallEnd = wall.GetEnd();
			situation.isWallOpen = wall.IsOpen(GetPlayerXY(), tuning_.bodyRadius);

			// 弾が穴を素通りして無くなっても、撃ち直せるようにする
			if (rubble_.GetRawMass() < tuning_.minMass && !rubble_.GetShot() && !rubble_.HasFragments()) {
				rubble_.AddMass(float(tuning_.lessonMass));
			}
		}

		const Tutorial::Order order = tutorial_.Update(deltaTime, situation, tuning_);
		speed_ = order.speed;
		if (order.isFinished) {
			walls_.Shift(tutorial_.GetBossHome() - walls_.GetBoss().z);
			phase_ = Phase::Play;
			phaseTime_ = 0.0f;
			stall_ = 0.0f;
			bounce_ = 0.0f;
			rubble_.Restart(travel_, tuning_, random_);
			return;
		}
		if (order.isWallPassed) {
			walls_.GetAll().front().isPassed = true;
			events_.isPassed = true;
		}
		if (order.shouldFling) {
			Fling();
		}

		const float flow = speed_ * deltaTime;
		travel_ += flow;
		if (order.movesWalls) {
			walls_.Shift(-flow);
		}
		if (tutorial_.GetStep() != Tutorial::Step::Flung) {
			events_.eaten += rubble_.UpdateLoose(flow, travel_, player_.GetPosition(), true, tuning_, random_);
			if (tutorial_.CanShoot() && input.shoot && rubble_.CanShoot(tuning_)) {
				Shoot();
			}
			UpdateShot(deltaTime);
		}
		events_.eaten += rubble_.UpdateFragments(deltaTime, flow, player_.GetPosition());
	}

	void Game::Fling() {
		walls_.RemoveLesson();
		rubble_.Lose(0.0f);
		rubble_.GetShot().reset();
		tutorial_.Fling(walls_.GetBoss().z);
		events_.isCrash = true;
		events_.position = player_.GetPosition();
	}

	void Game::Shoot() {
		events_.power = rubble_.Shoot(player_.GetPosition(), tuning_).power;
		events_.isShot = true;
	}

	void Game::UpdateShot(float deltaTime) {
		std::optional<Shot>& current = rubble_.GetShot();
		if (!current) {
			return;
		}
		const float before = current->position.z;
		current->position.z += tuning_.shotSpeed * deltaTime;
		current->travelled += tuning_.shotSpeed * deltaTime;

		const Shot shot = *current;
		for (Wall& wall : walls_.GetAll()) {
			if (wall.isPassed || wall.GetEnd() < before - 2.0f || wall.z > shot.position.z + speed_ * deltaTime) {
				continue;
			}
			// 窓を抜けた弾は、その先の壁まで飛んでいく
			if (wall.isBoss ? walls_.IsPierced() : wall.IsOpen({ shot.position.x, shot.position.y }, 0.5f)) {
				continue;
			}
			current.reset();
			HitWall(wall, shot);
			return;
		}
		if (shot.travelled > tuning_.shotRange) {
			current.reset();
		}
	}

	void Game::HitWall(Wall& wall, const Shot& shot) {
		const Vector2 center = { shot.position.x, shot.position.y };
		const float radius = CalcHoleRadius(shot.power, wall.isBoss);
		if (wall.isBoss) {
			// 撃った量に応じた数の層を掘る。チュートリアルでは、いくら撃っても効かない
			const int layers = phase_ == Phase::Tutorial ? 0
				: std::min(int(shot.mass / tuning_.fullMass * float(wall.layerCount) + 0.001f), walls_.GetRemainingLayers());
			if (layers > 0) {
				walls_.StartDrill(layers, center, radius);
			} else {
				events_.isDeflected = true;
			}
		} else {
			std::vector<Vector3> broken;
			for (int layer = 0; layer < wall.layerCount; ++layer) {
				wall.Break(layer, center, radius, Cell::Absorbed, &broken);
			}
			// 撃った分が全部戻り、さらに壊した分だけ増える
			const float gain = std::max(std::round(float(broken.size()) * tuning_.gainPerBlock), 1.0f);
			rubble_.AbsorbFromWall(broken, center, shot.mass + gain, random_);
			events_.gain = int(gain);
		}
		events_.isImpact = true;
		events_.power = shot.power;
		events_.position = { center.x, center.y, wall.z };
	}

	void Game::UpdateDrill(float deltaTime) {
		if (!walls_.UpdateDrill(deltaTime, tuning_.drillSeconds)) {
			return;
		}
		const Wall& boss = walls_.GetBoss();
		const Vector2& center = walls_.GetDigCenter();
		events_.isDrill = true;
		events_.position = { center.x, center.y, boss.z + float(walls_.GetDug() - 1) * boss.depth };
	}

	void Game::UpdateWalls(float flow) {
		for (Wall& wall : walls_.GetAll()) {
			const float before = wall.z;
			wall.z -= flow;
			if (wall.isPassed || phase_ != Phase::Play) {
				continue;
			}

			// 層の手前の面が、このフレームで自分を通り過ぎたか
			for (int layer = wall.isBoss ? walls_.GetOpenLayers() : 0; layer < wall.layerCount; ++layer) {
				const float offset = (float(layer) - 0.5f) * wall.depth;
				if (before + offset > tuning_.bodyRadius && wall.z + offset <= tuning_.bodyRadius
					&& wall.Touches(layer, GetPlayerXY(), tuning_.bodyRadius)) {
					Crash(wall);
					break;
				}
			}

			if (wall.isBoss) {
				if (walls_.IsPierced() && wall.GetEnd() < 0.0f) {
					phase_ = Phase::Clear;
					phaseTime_ = 0.0f;
					rubble_.ClearFragments();
					events_.isFinished = true;
				}
			} else if (wall.GetEnd() < -1.0f) {
				wall.isPassed = true;
				if (!crashedHere_) {
					++level_;
					events_.isPassed = true;
				}
				crashedHere_ = false;
			}
		}
	}

	void Game::Crash(Wall& wall) {
		++crashCount_;
		events_.isCrash = true;
		events_.position = player_.GetPosition();
		rubble_.Lose(tuning_.crashKeep);
		stall_ = 1.0f;
		if (wall.isBoss) {
			// 大きく弾かれ、溜め直してもう一度挑む。かけらが手に入るので、何度でも挑めば必ず貫ける
			bounce_ = tuning_.bossBounce;
			rubble_.AbsorbChips(player_.GetPosition(), tuning_, random_);
		} else {
			for (int layer = 0; layer < wall.layerCount; ++layer) {
				wall.Break(layer, GetPlayerXY(), tuning_.crashRadius, Cell::Scattered);
			}
			level_ = std::max(level_ - tuning_.crashLevels, 0);
			crashedHere_ = true;
		}
	}

	float Game::CalcHoleRadius(float power, bool isBoss) const {
		const float radius = tuning_.holeRadius + tuning_.holeGrow * std::sqrt(power);
		return isBoss ? std::max(radius * tuning_.bossHoleScale, tuning_.bossHoleMin) : radius;
	}

	int Game::GetNeedMass() const {
		return int(std::ceil(tuning_.fullMass * float(walls_.GetRemainingLayers()) / float(tuning_.bossLayers)));
	}

	const Wall* Game::GetNextWall() const {
		for (const Wall& wall : walls_.GetAll()) {
			// チュートリアルでは、練習用の壁と赤い壁だけを相手にする
			if (phase_ == Phase::Tutorial && !wall.isBoss && !(wall.isLesson && tutorial_.GetStep() == Tutorial::Step::Shoot)) {
				continue;
			}
			if (!wall.isPassed) {
				return &wall;
			}
		}
		return nullptr;
	}
}
