#include "RubbleParticles.h"
#include <Camera/Camera.h>

namespace RubbleDash {

	namespace {
		// 粒の数。シェーダー側の kCellParticles / kPieceParticles と合わせる
		constexpr uint32_t kBlueCellParticles = 4 * 4 * 4;
		constexpr uint32_t kBossCellParticles = 4 * 4 * 8;
		constexpr uint32_t kPieceParticles = 3 * 3 * 3;
		constexpr uint32_t kMaxLoose = 1024;
		constexpr uint32_t kVortexParticles = 65536;
		constexpr uint32_t kStreakParticles = 4000;

		constexpr float kFarDistance = 430.0f;		// 壁が見え始める距離
		constexpr float kGatherDistance = 110.0f;	// 見え始めてから、壁の形に集まりきるまでの距離
		constexpr float kBehindDistance = -20.0f;	// ここより後ろの壁は描かない
		constexpr float kAimDistance = 240.0f;		// 狙いを光らせる距離
		constexpr float kBlueCrackLength = 4.5f;	// 穴の縁から、ひびが届くマスの数
		constexpr float kBossCrackLength = 3.0f;
		constexpr float kNoRipple = 1000.0f;		// 波が抜けきっている秒数

		using SlotType = SHEngine::SlotRequest::Type;
	}

	std::unique_ptr<ParticleSystem> RubbleParticles::CreateSystem(uint32_t particleCount, bool isCube, ICC* icc) {
		auto particle = std::make_unique<ParticleSystem>((particleCount / 1024 + 1) * 1024, isCube, container_);
		particle->Initialize(icc);
		// 不透明で描いて深度で前後を決める。壁の奥や、まだ掘っていない層が透けて見えないようにするため
		particle->SetBlendMode(SHEngine::PSO::BlendStateID::Normal);
		particle->SetMSRotationBuffer();
		return particle;
	}

	RubbleParticles::RubbleParticles(SHEngine::BufferContainer* container, ICC* icc) {
		container_ = container;

		constexpr uint32_t kBlueParticles = kSlotCount * kSlotCells * kBlueCellParticles;
		constexpr uint32_t kBossParticles = kBossCells * kBossCellParticles;
		constexpr uint32_t kLooseParticles = kMaxLoose * kPieceParticles;

		blocks_ = CreateSystem(kBlueParticles + kBossParticles + kLooseParticles, true, icc);
		blocks_->SetMeshShader("Mesh/Particle/Block.MS.hlsl");
		blocks_->SetPixelShader("Game/RubbleDash/RubbleBlock.PS.hlsl");
		blocks_->SetDrawProfilePath("RubbleDash/[描画] block");

		lights_ = CreateSystem(kVortexParticles + kStreakParticles, false, icc);
		lights_->SetMeshShader("Mesh/Particle/Stretch.MS.hlsl");
		lights_->SetPixelShader("Game/RubbleDash/RubbleParticle.PS.hlsl");
		lights_->SetDrawProfilePath("RubbleDash/[描画] light");

		frameBuffer_ = container_->Create(BufferType::CBV, sizeof(FrameData), 1, BufferNum::MatchSwapChain, "Frame");
		slotBuffer_ = container_->Create(BufferType::CBV, sizeof(BlueSlot) * kSlotCount, 1, BufferNum::MatchSwapChain, "BlueSlots");
		blueCellBuffer_ = container_->Create(BufferType::SRV, sizeof(uint32_t), kSlotCount * kSlotCells, BufferNum::MatchSwapChain, "BlueCells");
		bossBuffer_ = container_->Create(BufferType::CBV, sizeof(BossData), 1, BufferNum::MatchSwapChain, "Boss");
		bossCellBuffer_ = container_->Create(BufferType::SRV, sizeof(uint32_t), kBossCells, BufferNum::MatchSwapChain, "BossCells");
		looseBuffer_ = container_->Create(BufferType::SRV, sizeof(LooseData), kMaxLoose, BufferNum::MatchSwapChain, "Loose");

		blueCells_.assign(size_t(kSlotCount) * kSlotCells, 0);
		bossCells_.assign(kBossCells, 0);
		loose_.assign(kMaxLoose, {});

		const Group blue = CreateGroup(blocks_.get(), "RubbleDashBlueWall", "BlueWall.CS.hlsl", kBlueParticles, Memory::Block, icc);
		Connect(blue, SlotType::CBV, 2, "Slots", slotBuffer_);
		Connect(blue, SlotType::SRV, 1, "Cells", blueCellBuffer_);

		const Group boss = CreateGroup(blocks_.get(), "RubbleDashBossWall", "BossWall.CS.hlsl", kBossParticles, Memory::Block, icc);
		Connect(boss, SlotType::CBV, 2, "Boss", bossBuffer_);
		Connect(boss, SlotType::SRV, 1, "Cells", bossCellBuffer_);

		const Group loose = CreateGroup(blocks_.get(), "RubbleDashLoose", "Loose.CS.hlsl", kLooseParticles, Memory::State, icc);
		Connect(loose, SlotType::SRV, 1, "Loose", looseBuffer_);

		CreateGroup(lights_.get(), "RubbleDashVortex", "Vortex.CS.hlsl", kVortexParticles, Memory::Velocity, icc);
		CreateGroup(lights_.get(), "RubbleDashStreak", "Streak.CS.hlsl", kStreakParticles, Memory::None, icc);
	}

	RubbleParticles::Group RubbleParticles::CreateGroup(ParticleSystem* particle, const std::string& name, const std::string& shader, uint32_t particleCount, Memory memory, ICC* icc) {
		Particle::Emitter* emitter = particle->CreateEmitter(int(particleCount), icc, name);

		Group group;
		group.update = emitter->SetUpdateGraph("Update");
		SHEngine::ComputeGraph* graph = group.update->GetGraph();
		// 保存されたグラフがあればそれを使う
		if (graph && graph->HasNoDispatch()) {
			group.graph = graph;
			group.node = graph->AppendDispatch("Particle/ForGame/RubbleDash/" + shader, "Particles");
		}

		Connect(group, SlotType::CBV, 1, "Frame", frameBuffer_);
		if (memory >= Memory::State) {
			Connect(group, SlotType::UAV, 4, "States",
				container_->Create(BufferType::SRV_UAV, sizeof(Vector4), particleCount, BufferNum::Single, name + "States"));
		}
		if (memory >= Memory::Velocity) {
			Connect(group, SlotType::UAV, 5, "Velocities",
				container_->Create(BufferType::SRV_UAV, sizeof(Vector3), particleCount, BufferNum::Single, name + "Velocities"));
		}
		if (memory >= Memory::Block) {
			Connect(group, SlotType::UAV, 6, "Centers",
				container_->Create(BufferType::SRV_UAV, sizeof(Vector3), particleCount, BufferNum::Single, name + "Centers"));
		}
		return group;
	}

	void RubbleParticles::Connect(const Group& group, SHEngine::SlotRequest::Type type, uint32_t registerIndex, const std::string& name, SHEngine::GPUBuffer* buffer) {
		group.update->Bind(name, buffer);
		if (group.graph) {
			group.graph->ConnectArgument(group.node, type, registerIndex, name);
		}
	}

	void RubbleParticles::Reset() {
		isReset_ = true;
		lastTravel_ = 0.0f;
		looseVisible_ = 0.0f;
		rippleTime_ = kNoRipple;
		slotWallIDs_.fill(0);
	}

	void RubbleParticles::Update(float deltaTime, const Game& game, const Events& events, float speedFeel, const Camera* camera, ICC* icc) {
		const Vector3 eye = camera->GetPosition();
		UploadFrame(deltaTime, game, events, speedFeel, eye);
		UploadBlueWalls(game);
		UploadBoss(game, eye);
		UploadLoose(game);

		for (ParticleSystem* particle : { blocks_.get(), lights_.get() }) {
			particle->Update(icc);
			particle->SetCamera(camera);
		}
	}

	void RubbleParticles::Draw(DCC* dcc) {
		blocks_->Draw(dcc);
		lights_->Draw(dcc);
	}

	void RubbleParticles::UploadFrame(float deltaTime, const Game& game, const Events& events, float speedFeel, const Vector3& eye) {
		time_ += deltaTime;
		rippleTime_ = std::min(rippleTime_ + deltaTime, kNoRipple);
		if (events.isDeflected || events.isCrash) {
			rippleCenter_ = events.position;
			rippleTime_ = 0.0f;
		}

		// 弾き飛ばされている間と、クリアした後は、漂う瓦礫を隠す
		const bool isLooseHidden = game.GetPhase() == Game::Phase::Clear || game.GetTutorial().GetStep() == Tutorial::Step::Flung;
		looseVisible_ = std::clamp(looseVisible_ + (isLooseHidden ? -6.0f : 2.0f) * deltaTime, 0.0f, 1.0f);

		FrameData frame;
		frame.playerPosition = game.GetPlayer().GetPosition();
		frame.deltaTime = deltaTime;
		frame.cameraPosition = eye;
		frame.time = time_;
		frame.flow = game.GetTravel() - lastTravel_;
		frame.travel = game.GetTravel();
		frame.speedFeel = speedFeel;
		frame.power = game.GetPower();
		frame.isReset = isReset_;
		frame.isShot = events.isShot;
		frame.isImpact = events.isImpact;
		frame.isCrash = events.isCrash;
		frame.isDeflected = events.isDeflected;
		frame.isClear = game.GetPhase() == Game::Phase::Clear;
		frame.looseVisible = looseVisible_;
		frame.looseLength = game.GetTuning().looseLength;
		frame.rippleCenter = rippleCenter_;
		frame.rippleTime = rippleTime_;
		frameBuffer_->CopyBuffer(&frame, sizeof(frame));

		lastTravel_ = game.GetTravel();
		isReset_ = false;
	}

	bool RubbleParticles::PackedWall::Accept(const Wall& wall) {
		if (id == wall.id && breakCount == wall.breakCount) {
			return false;
		}
		id = wall.id;
		breakCount = wall.breakCount;
		return true;
	}

	void RubbleParticles::PackCells(const Wall& wall, float crackLength, uint32_t* output, size_t maxCount) {
		constexpr float kFar = 1000.0f;
		constexpr float kDiagonal = 1.414f;
		const size_t count = std::min(wall.cells.size(), maxCount);
		if (wall.breakCount == 0) {
			for (size_t i = 0; i < count; ++i) {
				output[i] = uint32_t(wall.cells[i]);
			}
			return;
		}

		// 壊れたマスまでの距離を、層ごとに左上から、次に右下から伝えて求める
		holeDistances_.assign(wall.cells.size(), kFar);
		for (int layer = 0; layer < wall.layerCount; ++layer) {
			auto distance = [&](int x, int y) {
				const bool isInside = x >= 0 && x < wall.countX && y >= 0 && y < wall.countY;
				return isInside ? holeDistances_[wall.GetIndex(x, y, layer)] : kFar;
			};
			for (int y = 0; y < wall.countY; ++y) {
				for (int x = 0; x < wall.countX; ++x) {
					const size_t index = wall.GetIndex(x, y, layer);
					const bool isBroken = wall.cells[index] == Cell::Absorbed || wall.cells[index] == Cell::Scattered;
					// 手前の層に穴が開いていれば、その奥の面にもひびを入れる
					const float front = layer > 0 ? holeDistances_[wall.GetIndex(x, y, layer - 1)] + 1.0f : kFar;
					holeDistances_[index] = isBroken ? 0.0f : std::min({ front, distance(x - 1, y) + 1.0f, distance(x, y - 1) + 1.0f,
						distance(x - 1, y - 1) + kDiagonal, distance(x + 1, y - 1) + kDiagonal });
				}
			}
			for (int y = wall.countY - 1; y >= 0; --y) {
				for (int x = wall.countX - 1; x >= 0; --x) {
					float& current = holeDistances_[wall.GetIndex(x, y, layer)];
					current = std::min({ current, distance(x + 1, y) + 1.0f, distance(x, y + 1) + 1.0f,
						distance(x + 1, y + 1) + kDiagonal, distance(x - 1, y + 1) + kDiagonal });
				}
			}
		}
		for (size_t i = 0; i < count; ++i) {
			// 縁が一番深く、離れるほど浅い
			const float crack = std::clamp(1.0f - (holeDistances_[i] - 1.0f) / crackLength, 0.0f, 1.0f);
			output[i] = uint32_t(wall.cells[i]) | (uint32_t(crack * 255.0f) << 8);
		}
	}

	float RubbleParticles::CalcGather(const Wall& wall, const Tutorial& tutorial) {
		if (wall.isLesson) {
			return 1.0f - tutorial.GetWallRise();
		}
		// 弾き飛ばされ終わるころに、道をふさぐように集まる
		const float hidden = 1.0f - std::clamp((tutorial.GetReturn() - 0.6f) / 0.4f, 0.0f, 1.0f);
		const float distance = std::clamp((wall.z - (kFarDistance - kGatherDistance)) / kGatherDistance, 0.0f, 1.0f);
		return std::max(distance, hidden);
	}

	void RubbleParticles::UploadBlueWalls(const Game& game) {
		const std::vector<Wall>& walls = game.GetWalls().GetAll();
		auto isVisible = [](const Wall& wall) {
			return !wall.isBoss && wall.GetEnd() > kBehindDistance && wall.z < kFarDistance;
		};
		auto find = [&](uint32_t id) -> const Wall* {
			for (const Wall& wall : walls) {
				if (wall.id == id) {
					return &wall;
				}
			}
			return nullptr;
		};

		// 見えなくなった壁の枠を空け、新しく見えた壁に割り当てる
		for (uint32_t& id : slotWallIDs_) {
			const Wall* wall = id != 0 ? find(id) : nullptr;
			if (!wall || !isVisible(*wall)) {
				id = 0;
			}
		}
		for (const Wall& wall : walls) {
			if (!isVisible(wall) || std::find(slotWallIDs_.begin(), slotWallIDs_.end(), wall.id) != slotWallIDs_.end()) {
				continue;
			}
			const auto empty = std::find(slotWallIDs_.begin(), slotWallIDs_.end(), 0u);
			if (empty == slotWallIDs_.end()) {
				break;
			}
			*empty = wall.id;
		}

		const Tuning& tuning = game.GetTuning();
		const Vector3& player = game.GetPlayer().GetPosition();
		const Wall* next = game.GetNextWall();

		std::array<BlueSlot, kSlotCount> slots{};
		for (uint32_t i = 0; i < kSlotCount; ++i) {
			const Wall* wall = slotWallIDs_[i] != 0 ? find(slotWallIDs_[i]) : nullptr;
			if (!wall) {
				continue;
			}
			BlueSlot& slot = slots[i];
			slot.z = wall->z;
			slot.gather = CalcGather(*wall, game.GetTutorial());
			slot.id = wall->id;
			slot.breakCenter = wall->breakCenter;
			slot.countX = uint32_t(wall->countX);
			slot.countY = uint32_t(wall->countY);
			slot.layerCount = uint32_t(wall->layerCount);

			// 撃てて、撃たないと通れないときだけ、穴が開く範囲を光らせる
			if (wall == next && wall->z < kAimDistance && game.GetRubble().GetRawMass() >= tuning.minMass
				&& !wall->IsOpen({ player.x, player.y }, tuning.bodyRadius)) {
				slot.aimRadius = game.GetHoleRadius(false);
			}

			if (packedBlue_[i].Accept(*wall)) {
				PackCells(*wall, kBlueCrackLength, &blueCells_[size_t(i) * kSlotCells], kSlotCells);
			}
		}
		slotBuffer_->CopyBuffer(slots.data(), sizeof(slots));
		blueCellBuffer_->CopyBuffer(blueCells_.data(), sizeof(uint32_t) * blueCells_.size());
	}

	void RubbleParticles::UploadBoss(const Game& game, const Vector3& eye) {
		const Walls& walls = game.GetWalls();
		const Wall& boss = walls.GetBoss();
		const Tuning& tuning = game.GetTuning();
		const Vector3& player = game.GetPlayer().GetPosition();

		BossData data;
		data.z = boss.z;
		data.id = boss.id;
		data.cellSize = boss.cellSize;
		data.breakCenter = boss.breakCenter;
		data.layerDepth = boss.depth;
		data.dugCount = uint32_t(walls.GetDug());
		data.countX = uint32_t(boss.countX);
		data.countY = uint32_t(boss.countY);
		data.layerCount = uint32_t(boss.layerCount);

		// 遠くにあるうちから見せる。手前の壁の上から覗くよう、実際の遠近より大きめに描く
		const float distance = boss.z - eye.z;
		data.shownZ = std::min(distance, kFarDistance);
		data.squeeze = std::pow(std::min(kFarDistance / std::max(distance, 1.0f), 1.0f), 0.3f);

		// 少しでも掘れる量があれば、穴が開く範囲を光らせる
		const bool canDig = game.GetRubble().GetRawMass() * float(boss.layerCount) >= tuning.fullMass;
		if (&boss == game.GetNextWall() && game.GetPhase() == Game::Phase::Play && canDig && !walls.IsPierced() && boss.z < kAimDistance) {
			data.aimRadius = game.GetHoleRadius(true);
			data.aimCenter = walls.GetDug() > 0 ? walls.GetDigCenter() : Vector2{ player.x, player.y };
		}
		bossBuffer_->CopyBuffer(&data, sizeof(data));

		if (packedBoss_.Accept(boss)) {
			PackCells(boss, kBossCrackLength, bossCells_.data(), bossCells_.size());
		}
		bossCellBuffer_->CopyBuffer(bossCells_.data(), sizeof(uint32_t) * bossCells_.size());
	}

	void RubbleParticles::UploadLoose(const Game& game) {
		const std::vector<Loose>& source = game.GetRubble().GetLoose();
		const size_t count = std::min(source.size(), loose_.size());
		for (size_t i = 0; i < count; ++i) {
			loose_[i].position = source[i].position;
			loose_[i].size = source[i].size;
			loose_[i].seed = source[i].seed;
			loose_[i].eatenCount = source[i].eatenCount;
		}
		looseBuffer_->CopyBuffer(loose_.data(), sizeof(LooseData) * loose_.size());
	}
}
