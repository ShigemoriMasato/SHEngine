#include "Rubble.h"

namespace RubbleDash {

	namespace {
		constexpr float kTwoPi = 6.283f;
		constexpr float kNearZ = 10.0f;			// 漂う瓦礫を置き始める距離
		constexpr float kBehindZ = -18.0f;		// ここより後ろへ流れたら、奥へ回す
		constexpr float kRushSpeed = 50.0f;		// 破片が集まり始めるときの速さ
		constexpr float kRushAcceleration = 420.0f;
	}

	void Rubble::Reset(const Tuning& tuning, Random& random) {
		loose_.assign(size_t(tuning.looseCount), {});
		Restart(0.0f, tuning, random);
	}

	void Rubble::Restart(float travel, const Tuning& tuning, Random& random) {
		mass_ = float(int(tuning.startMass));
		fragments_.clear();
		shot_.reset();
		for (Loose& loose : loose_) {
			Place(loose, random.Range(kNearZ, tuning.looseLength), travel, random);
		}
	}

	Vector3 Rubble::GetTrail(float z, float travel) {
		const float s = travel + z;
		return {
			12.0f * std::sin(s * 0.017f) * std::cos(s * 0.0061f + 0.4f),
			9.5f + 6.0f * std::sin(s * 0.0133f + 2.0f),
			z
		};
	}

	void Rubble::Place(Loose& loose, float z, float travel, Random& random) {
		loose.seed = random.Next();
		loose.size = random.Range(0.3f, 0.65f);
		if (random.Next() < 0.75f) {
			const Vector3 center = GetTrail(z, travel);
			const float angle = random.Range(0.0f, kTwoPi);
			const float radius = 3.0f * std::sqrt(random.Next());
			loose.position = { center.x + std::cos(angle) * radius, std::max(center.y + std::sin(angle) * radius, 0.5f), z };
		} else {
			const float x = random.Range(-22.0f, 22.0f);
			const float y = random.Range(0.5f, 21.0f);
			loose.position = { x, y, z };
		}
	}

	int Rubble::UpdateLoose(float flow, float travel, const Vector3& player, bool canEat, const Tuning& tuning, Random& random) {
		int eaten = 0;
		const float radius = tuning.magnet + tuning.magnetGrow * std::sqrt(GetPower(tuning));
		for (Loose& loose : loose_) {
			loose.position.z -= flow;
			const Vector3 d = loose.position - player;
			if (canEat && d.x * d.x + d.y * d.y + d.z * d.z * 0.35f < radius * radius) {
				mass_ += 1.0f;
				++eaten;
				++loose.eatenCount;
				Place(loose, loose.position.z + tuning.looseLength - 4.0f, travel, random);
			} else if (loose.position.z < kBehindZ) {
				Place(loose, loose.position.z + tuning.looseLength + 14.0f, travel, random);
			} else if (loose.position.z > tuning.looseLength + 30.0f) {
				// 弾き飛ばされて遠ざかった物は、目の前に置き直す
				Place(loose, random.Range(kNearZ, tuning.looseLength), travel, random);
			}
		}
		return eaten;
	}

	void Rubble::AbsorbFromWall(const std::vector<Vector3>& positions, const Vector2& center, float total, Random& random) {
		if (positions.empty()) {
			mass_ += total;
			return;
		}
		for (const Vector3& position : positions) {
			const float dx = position.x - center.x;
			const float dy = position.y - center.y;
			const float inverse = 1.0f / std::max(std::sqrt(dx * dx + dy * dy), 0.7f);
			const float force = random.Range(8.0f, 24.0f);

			Fragment& fragment = fragments_.emplace_back();
			fragment.position = position;
			fragment.velocity.x = dx * inverse * force + random.Range(-5.0f, 5.0f);
			fragment.velocity.y = dy * inverse * force + random.Range(-3.0f, 9.0f);
			fragment.velocity.z = random.Range(4.0f, 34.0f);
			fragment.delay = random.Range(0.12f, 0.45f);
			fragment.worth = total / float(positions.size());
		}
	}

	void Rubble::AbsorbChips(const Vector3& player, const Tuning& tuning, Random& random) {
		const float worth = tuning.fullMass / float(tuning.bossLayers) * tuning.bossChipLayers / float(tuning.bossChips);
		for (int i = 0; i < tuning.bossChips; ++i) {
			Fragment& fragment = fragments_.emplace_back();
			fragment.position.x = player.x + random.Range(-6.0f, 6.0f);
			fragment.position.y = player.y + random.Range(-5.0f, 6.0f);
			fragment.position.z = player.z + random.Range(2.0f, 6.0f);
			fragment.velocity.x = random.Range(-18.0f, 18.0f);
			fragment.velocity.y = random.Range(-8.0f, 18.0f);
			fragment.velocity.z = random.Range(-40.0f, 10.0f);
			fragment.delay = random.Range(0.5f, 1.3f);
			fragment.worth = worth;
		}
	}

	int Rubble::UpdateFragments(float deltaTime, float flow, const Vector3& player) {
		int arrived = 0;
		for (size_t i = 0; i < fragments_.size();) {
			Fragment& fragment = fragments_[i];
			fragment.time += deltaTime;
			if (fragment.time < fragment.delay) {
				fragment.position += fragment.velocity * deltaTime;
				fragment.position.z -= flow;
				++i;
				continue;
			}
			// 集まり始めたら、だんだん速くプレイヤーへ向かう
			const Vector3 to = player - fragment.position;
			const float length = to.Length();
			const float move = (kRushSpeed + kRushAcceleration * (fragment.time - fragment.delay)) * deltaTime;
			if (length < move + 2.0f) {
				mass_ += fragment.worth;
				++arrived;
				fragment = fragments_.back();
				fragments_.pop_back();
			} else {
				fragment.position += to * (move / length);
				++i;
			}
		}
		return arrived;
	}

	const Shot& Rubble::Shoot(const Vector3& player, const Tuning& tuning) {
		Shot shot;
		shot.position = player;
		shot.power = GetPower(tuning);
		shot.mass = mass_;
		mass_ = 0.0f;
		return shot_.emplace(shot);
	}
}
