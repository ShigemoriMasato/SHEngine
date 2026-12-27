#include "Walls.h"

namespace RubbleDash {

	namespace {
		constexpr int kBlueCountX = 44;
		constexpr int kBlueCountY = 23;
		constexpr int kBossCountX = 60;
		constexpr int kBossCountY = 44;
		constexpr float kBossCellSize = 3.2f;
		constexpr float kWindowRadius = 3.4f;	// 撃たなくても通れる窓の大きさ
		constexpr float kDigMinHeight = 7.0f;	// 赤い壁の穴の中心は、これより低くしない

		/// @brief マスごとに決まった値 (0~1)
		float CellHash(int x, int y, int z) {
			uint32_t h = uint32_t(x) * 374761393u + uint32_t(y) * 668265263u + uint32_t(z) * 2147483647u;
			h = (h ^ (h >> 13)) * 1274126177u;
			return float((h ^ (h >> 16)) >> 8) / 16777216.0f;
		}
	}

	bool Wall::Touches(int layer, const Vector2& position, float radius) const {
		const float half = cellSize * 0.5f;
		const int x0 = std::max(int(std::floor((position.x - radius) / cellSize + countX * 0.5f)), 0);
		const int x1 = std::min(int(std::floor((position.x + radius) / cellSize + countX * 0.5f)), countX - 1);
		const int y0 = std::max(int(std::floor((position.y - radius) / cellSize)), 0);
		const int y1 = std::min(int(std::floor((position.y + radius) / cellSize)), countY - 1);
		for (int y = y0; y <= y1; ++y) {
			for (int x = x0; x <= x1; ++x) {
				if (!IsSolid(x, y, layer)) {
					continue;
				}
				const Vector3 cell = GetPosition(x, y, layer);
				const float dx = std::max(std::abs(cell.x - position.x) - half, 0.0f);
				const float dy = std::max(std::abs(cell.y - position.y) - half, 0.0f);
				if (dx * dx + dy * dy < radius * radius) {
					return true;
				}
			}
		}
		return false;
	}

	bool Wall::IsOpen(const Vector2& position, float radius) const {
		for (int layer = 0; layer < layerCount; ++layer) {
			if (Touches(layer, position, radius)) {
				return false;
			}
		}
		return true;
	}

	int Wall::Break(int layer, const Vector2& center, float radius, Cell result, std::vector<Vector3>* broken) {
		int count = 0;
		breakCenter = center;
		++breakCount;
		for (int y = 0; y < countY; ++y) {
			for (int x = 0; x < countX; ++x) {
				Cell& cell = cells[GetIndex(x, y, layer)];
				if (cell != Cell::Solid) {
					continue;
				}
				const Vector3 position = GetPosition(x, y, layer);
				const float dx = position.x - center.x;
				const float dy = position.y - center.y;
				// 縁を少しギザギザにする
				if (std::sqrt(dx * dx + dy * dy) > radius * (0.9f + 0.2f * CellHash(x, y, layer))) {
					continue;
				}
				cell = result;
				++count;
				if (broken) {
					broken->push_back(position);
				}
			}
		}
		return count;
	}

	void Walls::Build(const Tuning& tuning, Random& random) {
		walls_.clear();
		dug_ = 0;
		drillLeft_ = 0;
		drillWait_ = 0.0f;
		digCenter_ = {};

		float z = tuning.firstWall;
		for (int i = 0; i < tuning.wallCount; ++i) {
			Wall wall;
			wall.id = nextID_++;
			wall.z = z;
			wall.countX = kBlueCountX;
			wall.countY = kBlueCountY;
			wall.layerCount = i < 4 ? 2 : 3;
			wall.cells.assign(size_t(wall.countX) * wall.countY * wall.layerCount, Cell::Solid);

			// 1枚目は全面。そのあとは、撃たなくても通れる窓が開いた壁も混ぜる
			if (i % 3 == 2) {
				const float windowX = random.Range(-13.0f, 13.0f);
				const float windowY = random.Range(5.0f, 15.0f);
				for (int layer = 0; layer < wall.layerCount; ++layer) {
					for (int y = 0; y < wall.countY; ++y) {
						for (int x = 0; x < wall.countX; ++x) {
							const Vector3 position = wall.GetPosition(x, y, layer);
							if (std::max(std::abs(position.x - windowX), std::abs(position.y - windowY)) < kWindowRadius) {
								wall.cells[wall.GetIndex(x, y, layer)] = Cell::Empty;
							}
						}
					}
				}
			}

			// 上の縁を崩れた形にする
			for (int x = 0; x < wall.countX; ++x) {
				const int cut = int(random.Range(0.0f, 3.5f));
				for (int y = wall.countY - cut; y < wall.countY; ++y) {
					for (int layer = 0; layer < wall.layerCount; ++layer) {
						wall.cells[wall.GetIndex(x, y, layer)] = Cell::Empty;
					}
				}
			}

			walls_.push_back(std::move(wall));
			z += tuning.wallGap + tuning.wallGapGrow * float(i);
		}

		Wall boss;
		boss.id = nextID_++;
		boss.isBoss = true;
		boss.z = z + tuning.bossGap;
		boss.cellSize = kBossCellSize;
		boss.depth = tuning.bossDepth;
		boss.countX = kBossCountX;
		boss.countY = kBossCountY;
		boss.layerCount = tuning.bossLayers;
		boss.cells.assign(size_t(boss.countX) * boss.countY * boss.layerCount, Cell::Solid);
		walls_.push_back(std::move(boss));
	}

	void Walls::AddLesson(float z) {
		Wall wall = walls_.front();
		wall.id = nextID_++;
		wall.isLesson = true;
		wall.z = z;
		std::fill(wall.cells.begin(), wall.cells.end(), Cell::Solid);
		walls_.insert(walls_.begin(), std::move(wall));
	}

	void Walls::RemoveLesson() {
		if (walls_.front().isLesson) {
			walls_.erase(walls_.begin());
		}
	}

	void Walls::Shift(float distance) {
		for (Wall& wall : walls_) {
			wall.z += distance;
		}
	}

	void Walls::StartDrill(int layers, const Vector2& center, float radius) {
		if (dug_ == 0) {
			digCenter_ = { center.x, std::max(center.y, kDigMinHeight) };
		}
		drillLeft_ = layers;
		drillWait_ = 0.0f;
		drillRadius_ = radius;
	}

	bool Walls::UpdateDrill(float deltaTime, float secondsPerLayer) {
		drillWait_ -= deltaTime;
		if (drillLeft_ <= 0 || drillWait_ > 0.0f) {
			return false;
		}
		drillWait_ = secondsPerLayer;
		GetBoss().Break(dug_, digCenter_, drillRadius_, Cell::Scattered);
		++dug_;
		--drillLeft_;
		return true;
	}
}
