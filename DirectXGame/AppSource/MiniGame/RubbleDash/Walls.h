#pragma once
#include "Tuning.h"
#include <Utility/Vector.h>
#include <cstdint>
#include <vector>

namespace RubbleDash {

	/// @brief 壁の1マスの状態 (RubbleDash/Common.hlsli の kCell* と同じ値)
	enum class Cell : uint8_t {
		Empty = 0,		// 初めから無い
		Solid = 1,		// 壁
		Absorbed = 2,	// 撃たれて壊れ、プレイヤーに吸い込まれる
		Scattered = 3,	// 壊れて、飛び散る
	};

	/// @brief マス目でできた壁。当たり判定はこのマスで行い、見た目の粒もこのマスに従う
	struct Wall {
		uint32_t id = 0;				// 壁ごとに違う番号 (1から)。作り直すと変わる
		float z = 0.0f;
		float cellSize = 1.0f;
		float depth = 1.0f;				// 1層の厚み
		int countX = 0;
		int countY = 0;
		int layerCount = 0;
		std::vector<Cell> cells;
		bool isBoss = false;			// 赤い壁
		bool isLesson = false;			// チュートリアル用の壁
		bool isPassed = false;
		Vector2 breakCenter;			// 最後に壊された場所
		uint32_t breakCount = 0;		// 壊された回数。見た目が、壊れたことに気付くために使う

		size_t GetIndex(int x, int y, int layer) const { return (size_t(layer) * countY + y) * countX + x; }
		bool IsSolid(int x, int y, int layer) const { return cells[GetIndex(x, y, layer)] == Cell::Solid; }
		Vector3 GetPosition(int x, int y, int layer) const {
			return { (float(x) + 0.5f - countX * 0.5f) * cellSize, (float(y) + 0.5f) * cellSize, z + float(layer) * depth };
		}
		/// @brief 一番奥の面の位置
		float GetEnd() const { return z + depth * float(layerCount); }

		/// @brief その層で、半径 radius の球がマスに触れるか
		bool Touches(int layer, const Vector2& position, float radius) const;
		/// @brief その場所を、今の向きのまま通り抜けられるか
		bool IsOpen(const Vector2& position, float radius) const;
		/// @brief 丸く崩す
		/// @param broken nullptr でなければ、壊れたマスの場所を後ろに足す
		/// @return 壊れたマスの数
		int Break(int layer, const Vector2& center, float radius, Cell result, std::vector<Vector3>* broken = nullptr);
	};

	/// @brief 青い壁と赤い壁。穴を開ける、通れるかを答える。瓦礫のことは知らない
	class Walls {
	public:

		void Build(const Tuning& tuning, Random& random);
		/// @brief チュートリアル用の青い壁を、先頭に足す
		void AddLesson(float z);
		void RemoveLesson();
		/// @brief 全部の壁を奥へずらす
		void Shift(float distance);

		std::vector<Wall>& GetAll() { return walls_; }
		const std::vector<Wall>& GetAll() const { return walls_; }
		Wall& GetBoss() { return walls_.back(); }
		const Wall& GetBoss() const { return walls_.back(); }

		// ================- 赤い壁を掘る -================

		/// @brief layers 層を、1層ずつ順に掘り始める。2回目からは、同じ穴の続きを掘る
		void StartDrill(int layers, const Vector2& center, float radius);
		/// @return このフレームに1層掘ったら true
		bool UpdateDrill(float deltaTime, float secondsPerLayer);
		int GetDug() const { return dug_; }
		int GetRemainingLayers() const { return GetBoss().layerCount - dug_; }
		/// @brief 掘った層と、いま掘っている層の数。ここには当たらない
		int GetOpenLayers() const { return dug_ + drillLeft_; }
		bool IsPierced() const { return dug_ >= GetBoss().layerCount; }
		const Vector2& GetDigCenter() const { return digCenter_; }

	private:

		std::vector<Wall> walls_;	// 手前から順。最後が赤い壁
		uint32_t nextID_ = 1;

		int dug_ = 0;
		int drillLeft_ = 0;
		float drillWait_ = 0.0f;
		float drillRadius_ = 0.0f;
		Vector2 digCenter_;
	};
}
