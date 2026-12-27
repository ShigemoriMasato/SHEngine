#pragma once
#include "Game.h"
#include <Particle/ParticleSystem.h>
#include <array>
#include <memory>
#include <vector>

namespace RubbleDash {

	/// @brief 「突っ切る」の粒。壁も瓦礫も、すべて GPU パーティクルで描く。
	/// 壁と瓦礫は立方体の粒を組んだブロック、溜めた瓦礫と光の筋は細い粒にする
	/// どのマスが壊れたか・どれだけ溜めたかは Game に従い、粒の動きは ComputeShader が決める
	/// (Assets/Shader/Compute/Particle/ForGame/RubbleDash)
	class RubbleParticles {
	public:

		/// @param container GPUBuffer の作成先(非所有)。このクラスより長く残ること
		RubbleParticles(SHEngine::BufferContainer* container, ICC* icc);

		/// @brief やり直した。次の Update で、すべての粒を置き直す
		void Reset();
		/// @param deltaTime Game を進めた秒数の合計
		/// @param events Game を進めて起きたことの合計
		/// @param speedFeel 速さの演出の強さ (0~1)
		void Update(float deltaTime, const Game& game, const Events& events, float speedFeel, const Camera* camera, ICC* icc);
		void Draw(DCC* dcc);

	private:

		static constexpr uint32_t kSlotCount = 4;				// 同時に見える青い壁の数
		static constexpr uint32_t kSlotCells = 44 * 23 * 3;		// 青い壁1枚のマスの最大数
		static constexpr uint32_t kBossCells = 60 * 44 * 12;

		/// @brief Common.hlsli の Frame と同じ並び
		struct FrameData {
			Vector3 playerPosition;
			float deltaTime = 0.0f;

			Vector3 cameraPosition;
			float time = 0.0f;

			float flow = 0.0f;
			float travel = 0.0f;
			float speedFeel = 0.0f;
			float power = 0.0f;

			uint32_t isReset = 0;
			uint32_t isShot = 0;
			uint32_t isImpact = 0;
			uint32_t isCrash = 0;

			uint32_t isDeflected = 0;
			uint32_t isClear = 0;
			float looseVisible = 0.0f;
			float looseLength = 0.0f;

			Vector3 rippleCenter;
			float rippleTime = 0.0f;
		};
		static_assert(sizeof(FrameData) == 96, "Common.hlsli の Frame と合わせる");

		/// @brief BlueWall.CS.hlsl の Slot と同じ並び
		struct BlueSlot {
			float z = 0.0f;
			float gather = 0.0f;
			float aimRadius = 0.0f;
			uint32_t id = 0;		// 0 なら使っていない

			Vector2 breakCenter;
			uint32_t countX = 0;
			uint32_t countY = 0;

			uint32_t layerCount = 0;
			uint32_t padding[3] = {};
		};
		static_assert(sizeof(BlueSlot) == 48, "BlueWall.CS.hlsl の Slot と合わせる");

		/// @brief BossWall.CS.hlsl の Boss と同じ並び
		struct BossData {
			float z = 0.0f;
			float shownZ = 0.0f;
			float squeeze = 1.0f;
			uint32_t id = 0;

			Vector2 aimCenter;
			float aimRadius = 0.0f;
			float cellSize = 0.0f;

			Vector2 breakCenter;
			float layerDepth = 0.0f;
			uint32_t dugCount = 0;

			uint32_t countX = 0;
			uint32_t countY = 0;
			uint32_t layerCount = 0;
			uint32_t padding = 0;
		};
		static_assert(sizeof(BossData) == 64, "BossWall.CS.hlsl の Boss と合わせる");

		/// @brief Loose.CS.hlsl の Loose と同じ並び
		struct LooseData {
			Vector3 position;
			float size = 0.0f;
			float seed = 0.0f;
			uint32_t eatenCount = 0;
			float padding[2] = {};
		};
		static_assert(sizeof(LooseData) == 32, "Loose.CS.hlsl の Loose と合わせる");

		/// @brief 1種類の粒の、エミッターと更新グラフ
		struct Group {
			SHEngine::ComputeTrigger* update = nullptr;
			SHEngine::ComputeGraph* graph = nullptr;		// 保存済みのグラフを使うときは nullptr
			SHEngine::GraphNodeID node = SHEngine::kInvalidNodeID;
		};
		/// @brief 粒ごとに持つデータ
		enum class Memory {
			None,
			State,
			Velocity,	// State も持つ
			Block,		// State と Velocity も持つ。塊ごと崩れるブロック用
		};
		Group CreateGroup(ParticleSystem* particle, const std::string& name, const std::string& shader, uint32_t particleCount, Memory memory, ICC* icc);
		std::unique_ptr<ParticleSystem> CreateSystem(uint32_t particleCount, bool isCube, ICC* icc);
		/// @brief グラフの引数にバッファをつなぐ
		static void Connect(const Group& group, SHEngine::SlotRequest::Type type, uint32_t registerIndex, const std::string& name, SHEngine::GPUBuffer* buffer);

		void UploadFrame(float deltaTime, const Game& game, const Events& events, float speedFeel, const Vector3& eye);
		void UploadBlueWalls(const Game& game);
		void UploadBoss(const Game& game, const Vector3& eye);
		void UploadLoose(const Game& game);

		/// @brief シェーダーへ送るマスの値を作る。下位8bitが状態、次の8bitがひびの深さ
		/// @param crackLength 穴の縁から、ひびが届くマスの数
		void PackCells(const Wall& wall, float crackLength, uint32_t* output, size_t maxCount);
		static float CalcGather(const Wall& wall, const Tutorial& tutorial);

		SHEngine::BufferContainer* container_ = nullptr;
		std::unique_ptr<ParticleSystem> blocks_;	// 立方体の粒
		std::unique_ptr<ParticleSystem> lights_;	// 動く向きに伸びる、細い粒

		SHEngine::GPUBuffer* frameBuffer_ = nullptr;
		SHEngine::GPUBuffer* slotBuffer_ = nullptr;
		SHEngine::GPUBuffer* blueCellBuffer_ = nullptr;
		SHEngine::GPUBuffer* bossBuffer_ = nullptr;
		SHEngine::GPUBuffer* bossCellBuffer_ = nullptr;
		SHEngine::GPUBuffer* looseBuffer_ = nullptr;

		std::array<uint32_t, kSlotCount> slotWallIDs_{};	// 0 なら空き
		/// @brief マスの値を作ったときの壁。変わっていなければ作り直さない
		struct PackedWall {
			uint32_t id = 0;
			uint32_t breakCount = 0;
			bool Accept(const Wall& wall);
		};
		std::array<PackedWall, kSlotCount> packedBlue_{};
		PackedWall packedBoss_;
		std::vector<float> holeDistances_;	// PackCells の作業用
		std::vector<uint32_t> blueCells_;
		std::vector<uint32_t> bossCells_;
		std::vector<LooseData> loose_;

		bool isReset_ = true;
		float time_ = 0.0f;
		float lastTravel_ = 0.0f;
		float looseVisible_ = 0.0f;
		Vector3 rippleCenter_;
		float rippleTime_ = 0.0f;
	};
}
