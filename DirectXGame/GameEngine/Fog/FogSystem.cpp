#include "FogSystem.h"
#include <Compute/Graph/Node/LoopNode.h>
#include <algorithm>
#include <cmath>
#include <initializer_list>

#ifdef USE_IMGUI
#include <imgui/imgui.h>
#endif

namespace {

	// 1スレッドグループのスレッド数 (シェーダーの numthreads と合わせる)
	constexpr int kThreadGroupSize = 64;
	// 1回のASスレッドが受け持つ粒の数 (Fog.AS / Fog.MS と合わせる)
	constexpr uint32_t kParticlesPerASThread = 16 * 64;

	constexpr const char* kShaderDir = "Fog/";

}

FogSystem::FogSystem(SHEngine::BufferContainer* parent) {
	container_ = parent->CreateChild("Fog");
	configBuffer_ = container_->Create(BufferType::CBV, sizeof(GPUConfig), 1, BufferNum::MatchSwapChain, "FogConfig");
	cameraBuffer_ = container_->Create(BufferType::CBV, sizeof(CameraData), 1, BufferNum::MatchSwapChain, "FogCamera");

	updateTrigger_ = std::make_unique<SHEngine::ComputeTrigger>("Fog/Update");

	clearGrid_ = std::make_unique<SHEngine::ComputeObject>("Fog/ClearGrid");
	clearGrid_->Initialize();
	clearGrid_->SetShader(std::string(kShaderDir) + "ClearGrid.CS.hlsl");
	initializeParticles_ = std::make_unique<SHEngine::ComputeObject>("Fog/InitializeParticles");
	initializeParticles_->Initialize();
	initializeParticles_->SetShader(std::string(kShaderDir) + "InitializeParticles.CS.hlsl");

	renderer_ = std::make_unique<SHEngine::MeshRenderer>();
	renderer_->SetAS("Mesh/Fog/Fog.AS.hlsl");
	renderer_->SetMS("Mesh/Fog/Fog.MS.hlsl");
	renderer_->SetPS("Game/Fog.PS.hlsl");
	// 半透明の粒なので深度は書かない
	renderer_->SetDepthStencil(SHEngine::PSO::DepthStencilID::Transparent);
	SetBlendMode(SHEngine::PSO::BlendStateID::Normal);
}

FogSystem::~FogSystem() = default;

// ============================================================
// 初期化
// ============================================================

void FogSystem::Initialize(const BuildConfig& buildConfig, ICC* icc) {
	buildConfig_ = buildConfig;
	buildConfig_.gridWidth = std::max(buildConfig_.gridWidth, 2u);
	buildConfig_.gridHeight = std::max(buildConfig_.gridHeight, 2u);
	buildConfig_.cellSize = std::max(buildConfig_.cellSize, 0.01f);
	buildConfig_.particleCount = std::max(buildConfig_.particleCount, 1u);
	if (buildConfig_.fogTopY < buildConfig_.fogBottomY) {
		std::swap(buildConfig_.fogTopY, buildConfig_.fogBottomY);
	}

	CreateBuffers();
	SetupGraph();

	// 描画 (バッファを作り直したので付け直す)
	renderer_->ResetGPUBuffers();
	renderer_->SetASBuffers(BufferType::CBV, 0, { configBuffer_ });
	renderer_->SetMSBuffers(BufferType::CBV, 0, { configBuffer_, cameraBuffer_ });
	renderer_->SetMSBuffers(BufferType::SRV, 0, { buffers_.positions });
	renderer_->SetPSBuffers(BufferType::SRV, 0, { buffers_.colors });
	renderer_->SetDispatchGroup(buildConfig_.particleCount / kParticlesPerASThread + 1);

	// 初期化用の設定。位置・速度はまだないので、範囲と粒の数だけ使う
	UploadConfig(0.0f, { 0.0f, 0.5f * (buildConfig_.fogBottomY + buildConfig_.fogTopY), 0.0f }, { 0.0f, 0.0f, 0.0f }, 0.0f);
	initConfigBuffer_->CopyBuffer(&gpuConfig_, sizeof(GPUConfig));

	// 風と圧力を0にする (発散・渦度は毎フレーム全マス書くので不要)
	clearGrid_->ResetGPUBuffers();
	clearGrid_->SetGPUBuffers(BufferType::CBV, 0, { initConfigBuffer_ });
	clearGrid_->SetGPUBuffers(BufferType::UAV, 0, { buffers_.velocityA, buffers_.velocityB, buffers_.pressureA, buffers_.pressureB });
	clearGrid_->SetExecuteNum(int(GetCellCount()), kThreadGroupSize);
	clearGrid_->Execute(icc);

	// 粒を範囲内に散らし、そこを戻る位置にする
	initializeParticles_->ResetGPUBuffers();
	initializeParticles_->SetGPUBuffers(BufferType::CBV, 0, { initConfigBuffer_ });
	initializeParticles_->SetGPUBuffers(BufferType::UAV, 0, { buffers_.positions, buffers_.basePositions, buffers_.velocities, buffers_.colors });
	initializeParticles_->SetExecuteNum(int(buildConfig_.particleCount), kThreadGroupSize);
	initializeParticles_->Execute(icc);

	planeInitialized_ = false;
	gridInitialized_ = false;
}

void FogSystem::CreateBuffers() {
	// 前のバッファはグループごと捨てる (GPUが使い終わるまで解放は待たれる)
	if (bufferGroup_) {
		container_->ReleaseChild(bufferGroup_->GetName());
	}
	bufferGroup_ = container_->CreateChild("Buffers");

	const uint32_t cells = GetCellCount();
	const uint32_t particles = buildConfig_.particleCount;
	auto create = [&](size_t stride, uint32_t num, const char* name) {
		// 前のフレームから引き継ぐので、フレームごとに分けない
		return bufferGroup_->Create(BufferType::SRV_UAV, stride, num, BufferNum::Single, name);
		};
	buffers_.velocityA = create(sizeof(Vector2), cells, "VelocityA");
	buffers_.velocityB = create(sizeof(Vector2), cells, "VelocityB");
	buffers_.pressureA = create(sizeof(float), cells, "PressureA");
	buffers_.pressureB = create(sizeof(float), cells, "PressureB");
	buffers_.divergence = create(sizeof(float), cells, "Divergence");
	buffers_.curl = create(sizeof(float), cells, "Curl");
	buffers_.positions = create(sizeof(Vector3), particles, "Positions");
	buffers_.basePositions = create(sizeof(Vector3), particles, "BasePositions");
	buffers_.velocities = create(sizeof(Vector3), particles, "Velocities");
	buffers_.colors = create(sizeof(Vector4), particles, "Colors");
	initConfigBuffer_ = bufferGroup_->Create(BufferType::CBV, sizeof(GPUConfig), 1, BufferNum::MatchSwapChain, "InitConfig");
}

void FogSystem::SetupGraph() {
	SHEngine::ComputeTrigger* trigger = updateTrigger_.get();
	trigger->Bind("FogConfig", configBuffer_);
	trigger->Bind("VelocityA", buffers_.velocityA);
	trigger->Bind("VelocityB", buffers_.velocityB);
	trigger->Bind("PressureA", buffers_.pressureA);
	trigger->Bind("PressureB", buffers_.pressureB);
	trigger->Bind("Divergence", buffers_.divergence);
	trigger->Bind("Curl", buffers_.curl);
	trigger->Bind("Positions", buffers_.positions);
	trigger->Bind("BasePositions", buffers_.basePositions);
	trigger->Bind("Velocities", buffers_.velocities);
	trigger->Bind("Colors", buffers_.colors);
	trigger->SetCount("Cells", GetCellCount());
	trigger->SetCount("Particles", buildConfig_.particleCount);

	SHEngine::ComputeGraph* graph = trigger->GetGraph();
	if (!graph || !graph->HasNoDispatch()) {
		// 保存されたグラフを使う
		return;
	}

	// ---- 既定の処理 (保存がないときだけ組む) ----
	using Type = SHEngine::SlotRequest::Type;
	struct Pin {
		Type type;
		uint32_t registerIndex;
		const char* argument;
	};
	auto dispatch = [&](const char* shader, const char* count, std::initializer_list<Pin> pins) {
		const SHEngine::GraphNodeID id = graph->AppendDispatch(std::string(kShaderDir) + shader, count);
		graph->ConnectArgument(id, Type::CBV, 0, "FogConfig");
		for (const Pin& pin : pins) {
			graph->ConnectArgument(id, pin.type, pin.registerIndex, pin.argument);
		}
		};

	// ② 移流: A → B
	dispatch("Advect.CS.hlsl", "Cells", { { Type::SRV, 0, "VelocityA" }, { Type::UAV, 0, "VelocityB" } });
	// ① 外力: B に足す
	dispatch("AddForce.CS.hlsl", "Cells", { { Type::UAV, 0, "VelocityB" } });
	// ④ 渦度強調: 渦度を測り、B に回し足す
	dispatch("Vorticity.CS.hlsl", "Cells", { { Type::SRV, 0, "VelocityB" }, { Type::UAV, 0, "Curl" } });
	dispatch("Confinement.CS.hlsl", "Cells", { { Type::SRV, 0, "Curl" }, { Type::UAV, 0, "VelocityB" } });
	// ③ 圧力投影: 発散 → 前フレームの圧力をグリッドのずれに合わせて A→B へ移す
	//    → 圧力(B→A, A→B を回数の半分くり返す) → 最後の1回で A へ → 坂を引く
	dispatch("Divergence.CS.hlsl", "Cells", { { Type::SRV, 0, "VelocityB" }, { Type::UAV, 0, "Divergence" } });
	dispatch("ScrollPressure.CS.hlsl", "Cells", { { Type::SRV, 0, "PressureA" }, { Type::UAV, 0, "PressureB" } });
	graph->AppendNode<SHEngine::LoopBeginNode>().countArgument = "PressureHalfIterations";
	dispatch("Jacobi.CS.hlsl", "Cells", { { Type::SRV, 0, "PressureB" }, { Type::SRV, 1, "Divergence" }, { Type::UAV, 0, "PressureA" } });
	dispatch("Jacobi.CS.hlsl", "Cells", { { Type::SRV, 0, "PressureA" }, { Type::SRV, 1, "Divergence" }, { Type::UAV, 0, "PressureB" } });
	graph->AppendNode<SHEngine::LoopEndNode>();
	dispatch("Jacobi.CS.hlsl", "Cells", { { Type::SRV, 0, "PressureB" }, { Type::SRV, 1, "Divergence" }, { Type::UAV, 0, "PressureA" } });
	dispatch("Project.CS.hlsl", "Cells", { { Type::SRV, 0, "VelocityB" }, { Type::SRV, 1, "PressureA" }, { Type::UAV, 0, "VelocityA" } });
	// ⑤ 粒: 風に乗せ、ばねで戻す
	dispatch("UpdateParticles.CS.hlsl", "Particles", {
		{ Type::SRV, 0, "VelocityA" }, { Type::SRV, 1, "BasePositions" },
		{ Type::UAV, 0, "Positions" }, { Type::UAV, 1, "Velocities" }, { Type::UAV, 2, "Colors" } });
}

// ============================================================
// 更新・描画
// ============================================================

void FogSystem::Update(float deltaTime, const Vector3& playerPosition, const Vector3& playerVelocity, float playerRadius, ICC* icc) {
	// ImGuiで頼まれた作り直しは、Computeに積むこのタイミングで行う
	if (rebuildRequested_) {
		rebuildRequested_ = false;
		Initialize(buildConfig_, icc);
	}

	// 処理落ちしたフレームで流体とばねが暴れないようにする
	deltaTime = std::clamp(deltaTime, 0.0f, 0.05f);
	// floatの精度が落ちないよう、乱れの時間は一定で巻き戻す (模様が一瞬変わるだけ)
	time_ = std::fmod(time_ + deltaTime, 1000.0f);

	// 平面の高さはプレイヤーのyに遅れて追従する (ジャンプで過去の風が一緒に跳ねないように)
	if (!planeInitialized_) {
		planeY_ = playerPosition.y;
		planeInitialized_ = true;
	} else {
		planeY_ += (playerPosition.y - planeY_) * (1.0f - std::exp(-config_.planeFollowRate * deltaTime));
	}

	FollowPlayer(playerPosition);

	UploadConfig(deltaTime, playerPosition, playerVelocity, playerRadius);
	configBuffer_->CopyBuffer(&gpuConfig_, sizeof(GPUConfig));

	// 圧力は「ループ(2回ずつ) + 最後の1回」で A に戻るので、回数は奇数になる
	updateTrigger_->SetCount("PressureHalfIterations", config_.pressureIterations / 2);
	updateTrigger_->Fire(icc);
}

void FogSystem::FollowPlayer(const Vector3& playerPosition) {
	// プレイヤーがいるマスを中心にする。1マス単位で動かすので、風・圧力は補間せず丸ごとずらせる
	const float cellSize = buildConfig_.cellSize;
	const int32_t cellX = int32_t(std::floor(playerPosition.x / cellSize)) - int32_t(buildConfig_.gridWidth / 2);
	const int32_t cellZ = int32_t(std::floor(playerPosition.z / cellSize)) - int32_t(buildConfig_.gridHeight / 2);

	if (!gridInitialized_) {
		// 作った直後は風も圧力も0なので、ずらす必要はない
		gridInitialized_ = true;
		gridShiftX_ = 0;
		gridShiftZ_ = 0;
	} else {
		gridShiftX_ = cellX - gridCellX_;
		gridShiftZ_ = cellZ - gridCellZ_;
	}
	gridCellX_ = cellX;
	gridCellZ_ = cellZ;
}

void FogSystem::UploadConfig(float deltaTime, const Vector3& playerPosition, const Vector3& playerVelocity, float playerRadius) {
	GPUConfig& gpu = gpuConfig_;
	gpu.gridWidth = buildConfig_.gridWidth;
	gpu.gridHeight = buildConfig_.gridHeight;
	gpu.cellSize = buildConfig_.cellSize;
	gpu.deltaTime = deltaTime;

	gpu.gridOrigin = { float(gridCellX_) * buildConfig_.cellSize, float(gridCellZ_) * buildConfig_.cellSize };
	gpu.planeY = planeY_;
	gpu.thickness = std::max(config_.thickness, 0.01f);

	gpu.playerPosition = playerPosition;
	gpu.playerRadius = playerRadius;
	gpu.playerVelocity = playerVelocity;
	gpu.forceRadius = std::max(config_.forceRadius, 0.01f);

	gpu.forceStrength = config_.forceStrength;
	gpu.velocityDissipation = config_.velocityDissipation;
	gpu.vorticity = config_.vorticity;
	gpu.springStiffness = config_.springStiffness;

	gpu.particleDamping = config_.particleDamping;
	gpu.windInfluence = config_.windInfluence;
	gpu.windFollowRate = config_.windFollowRate;
	gpu.pushRadiusScale = config_.pushRadiusScale;

	gpu.color = config_.color;

	gpu.particleCount = buildConfig_.particleCount;
	gpu.particleSize = config_.particleSize;
	gpu.fogBottomY = buildConfig_.fogBottomY;
	gpu.fogTopY = buildConfig_.fogTopY;

	gpu.seed = buildConfig_.seed;
	gpu.time = time_;
	gpu.particleVariation = std::clamp(config_.particleVariation, 0.0f, 1.0f);
	gpu.turbulence = config_.turbulence;

	gpu.turbulenceScale = std::max(config_.turbulenceScale, 0.001f);
	gpu.turbulenceSpeed = config_.turbulenceSpeed;
	gpu.verticalScatter = config_.verticalScatter;

	gpu.gridShiftX = gridShiftX_;
	gpu.gridShiftZ = gridShiftZ_;
	gpu.fogAreaOrigin = {
		buildConfig_.fogCenter.x - 0.5f * buildConfig_.fogSize.x,
		buildConfig_.fogCenter.y - 0.5f * buildConfig_.fogSize.y };
	gpu.fogAreaSize = buildConfig_.fogSize;
}

void FogSystem::Draw(DCC* dcc) {
	if (!camera_) {
		return;
	}
	CameraData camera;
	camera.vpMatrix = camera_->GetVPMatrix();
	camera.billboardMatrix = camera_->GetBillboardMatrix();
	cameraBuffer_->CopyBuffer(&camera, sizeof(CameraData));
	renderer_->Draw(dcc);
}

void FogSystem::SetBlendMode(SHEngine::PSO::BlendStateID blendMode) {
	// 色 (SV_TARGET) とブラーマスク (SV_TARGET1)
	renderer_->SetBlendState(blendMode, 0);
	renderer_->SetBlendState(blendMode, 1);
}

// ============================================================
// ImGui
// ============================================================

void FogSystem::DrawImGui() {
#ifdef USE_IMGUI
	ImGui::SeparatorText("流体");
	int iterations = int(config_.pressureIterations);
	if (ImGui::SliderInt("圧力の回数", &iterations, 2, 80)) {
		config_.pressureIterations = uint32_t(std::max(iterations, 2));
	}
	ImGui::DragFloat("風の減衰", &config_.velocityDissipation, 0.05f, 0.0f, 20.0f);
	ImGui::DragFloat("渦度強調", &config_.vorticity, 0.1f, 0.0f, 100.0f);
	ImGui::DragFloat("風を起こす範囲", &config_.forceRadius, 0.05f, 0.1f, 20.0f);
	ImGui::DragFloat("風を起こす強さ", &config_.forceStrength, 0.1f, 0.0f, 100.0f);

	ImGui::SeparatorText("平面");
	ImGui::Text("planeY: %.2f", planeY_);
	ImGui::DragFloat("追従の速さ", &config_.planeFollowRate, 0.05f, 0.0f, 30.0f);
	ImGui::DragFloat("厚み", &config_.thickness, 0.05f, 0.05f, 20.0f);

	ImGui::SeparatorText("粒");
	ImGui::DragFloat("風に乗る強さ", &config_.windInfluence, 0.02f, 0.0f, 10.0f);
	ImGui::DragFloat("風への追従", &config_.windFollowRate, 0.05f, 0.0f, 50.0f);
	ImGui::DragFloat("ばね", &config_.springStiffness, 0.05f, 0.0f, 50.0f);
	ImGui::DragFloat("減衰", &config_.particleDamping, 0.05f, 0.0f, 50.0f);
	ImGui::DragFloat("押し出す半径(倍)", &config_.pushRadiusScale, 0.02f, 0.0f, 5.0f);
	ImGui::DragFloat("大きさ", &config_.particleSize, 0.005f, 0.005f, 2.0f);
	ImGui::ColorEdit4("色", &config_.color.x);

	ImGui::SeparatorText("散り方");
	ImGui::SliderFloat("ばらつき", &config_.particleVariation, 0.0f, 1.0f);
	ImGui::DragFloat("乱れの強さ", &config_.turbulence, 0.02f, 0.0f, 20.0f);
	ImGui::DragFloat("乱れの細かさ", &config_.turbulenceScale, 0.01f, 0.01f, 10.0f);
	ImGui::DragFloat("乱れの変化の速さ", &config_.turbulenceSpeed, 0.01f, 0.0f, 10.0f);
	ImGui::DragFloat("上下に散らす割合", &config_.verticalScatter, 0.01f, 0.0f, 3.0f);
	ImGui::TextDisabled("すべて0で、風にそのまま乗る動き(ラテアート風)");

	ImGui::SeparatorText("作り直しが必要な設定");
	int grid[2] = { int(buildConfig_.gridWidth), int(buildConfig_.gridHeight) };
	if (ImGui::InputInt2("マス数", grid)) {
		buildConfig_.gridWidth = uint32_t(std::clamp(grid[0], 2, 1024));
		buildConfig_.gridHeight = uint32_t(std::clamp(grid[1], 2, 1024));
	}
	ImGui::DragFloat("1マスの大きさ", &buildConfig_.cellSize, 0.01f, 0.05f, 10.0f);
	ImGui::DragFloat2("霧の中心(XZ)", &buildConfig_.fogCenter.x, 0.1f);
	ImGui::DragFloat2("霧の大きさ(XZ)", &buildConfig_.fogSize.x, 0.1f, 0.1f, 4096.0f);
	int particles = int(buildConfig_.particleCount);
	if (ImGui::InputInt("粒の数", &particles, 1024, 16384)) {
		buildConfig_.particleCount = uint32_t(std::clamp(particles, 1, 1 << 22));
	}
	ImGui::DragFloatRange2("高さの範囲", &buildConfig_.fogBottomY, &buildConfig_.fogTopY, 0.05f);
	int seed = int(buildConfig_.seed);
	if (ImGui::InputInt("乱数", &seed)) {
		buildConfig_.seed = uint32_t(seed);
	}
	ImGui::Text("流体の範囲(プレイヤー中心): %.1f x %.1f", buildConfig_.cellSize * float(buildConfig_.gridWidth), buildConfig_.cellSize * float(buildConfig_.gridHeight));
	if (ImGui::Button("作り直す")) {
		rebuildRequested_ = true;
	}
#endif
}
