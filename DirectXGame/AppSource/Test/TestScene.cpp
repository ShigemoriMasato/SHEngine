#include "TestScene.h"
#include <Render/Buffer/ResourceRegistry.h>
#include <Compute/Graph/ComputeGraph.h>
#include <algorithm>

TestScene::TestScene() {
}

TestScene::~TestScene() {
	Save();
}

void TestScene::Initialize() {
	// GPUリソースの作成(作成済みなら何もしない)
	SystemInitialize();

	// ↓↓↓ ここから下は呼ぶたびに状態を初期化する(GPUリソースは作らない) ==============

	gameCamera_->SetProjectionMatrix(PerspectiveFovDesc());

	orthoCamera_.SetProjectionMatrix(OrthographicDesc());
	orthoCamera_.MakeMatrix();

	debugCamera_->Initialize(input_);

	bezierEditor_ = std::make_unique<BezierEditor>();
	pathProfileEditor_ = std::make_unique<PathProfileEditor>(textureManager_, modelManager_, bezierEditor_.get());

	// エディタを作り直したので Revision が変わっている。次の UpdatePathEmit で設定し直す
	pathRevision_ = UINT32_MAX;
	profileRevision_ = UINT32_MAX;
	pathEmitDirty_ = true;

	// ===================== 超えられない壁 =================================

	particleSystem_.SetCamera(debugCamera_.get());

	// モデル内部への配置を、次のエミッターの更新で1回実行する(処理の中身は SystemInitialize で Trigger に設定済み)
	emitter_->Request("InnerModel");

	deltaTime_ = container_->Create(BufferType::CBV, sizeof(float));
	deltaTime_->SetName("DeltaTime");
}
 
void TestScene::SystemInitialize() {
	// 何回呼んでもGPUリソースを作り直さないよう、作成済みのものは飛ばす

	// Camera はコンストラクタで定数バッファを作る
	if (!debugCamera_) {
		debugCamera_ = std::make_unique<DebugCamera>();
	}
	if (!gameCamera_) {
		gameCamera_ = std::make_unique<Camera>();
	}

	if (!grid_) {
		grid_ = std::make_unique<Grid>();
		grid_->Initialize();
	}

	if (!container_) {
		container_ = std::make_unique<SHEngine::BufferContainer>();
		container_->SetName("FillModel");
	}

	// パーティクル。ParticleSystem::Initialize はフリーリストを初期化するので、エミッターを作る前に1回だけ呼ぶ
	if (!emitter_) {
		particleSystem_.Initialize(computeContext_);
		emitter_ = particleSystem_.CreateEmitter(1024 * 1024, computeContext_, "FillModel");
		auto* update = emitter_->SetUpdateGraph("Update");

		// モデル内部への配置。処理(バッファとグラフ)を Trigger に設定するだけで、実行は Initialize で Request する
		auto* innerModel = emitter_->CreateTrigger("InnerModel");
		auto model = modelManager_->GetModelData("Gear");
		Particle::InnerModel::EmitInnerModel(innerModel, container_.get(), 1024 * 1024, model, 0.01f, { 0.3f, 0.3f, 0.3f, 0.3f });
		container_->Create(BufferType::SRV_UAV, sizeof(Vector3), emitter_->GetParticleCount(), BufferNum::Single, "BasePosition");

		// Sphere (PushAside/Sphere.CS.hlsl の t1 / b1)
		sphereBuffer_ = container_->Create(BufferType::SRV, sizeof(Sphere), kMaxSphereCount, BufferNum::MatchSwapChain, "Spheres");
		sphereConfigBuffer_ = container_->Create(BufferType::CBV, sizeof(Config), 1, BufferNum::MatchSwapChain, "SphereConfig");
		container_->Create(BufferType::SRV_UAV, sizeof(Vector3), emitter_->GetParticleCount(), BufferNum::Single, "Stress");
		update->Bind("Spheres", sphereBuffer_);
		update->Bind("SphereConfig", sphereConfigBuffer_);
	} else {
		emitter_->Request("InnerModel");
	}

	// 曲線 + 部品構成。中身(曲線・部品構成)は UpdatePathEmit で選んだものを設定する。パーティクルは初期状態で scale 0 (非表示)
	if (!pathEmitter_) {
		pathContainer_ = container_->CreateChild("PathEmit");
		pathEmitter_ = particleSystem_.CreateEmitter(kPathParticleCount, computeContext_, "PathEmit");
		pathEmitter_->CreateTrigger("Path");
	}
}

std::unique_ptr<IScene> TestScene::Update() {
	debugCamera_->Update(commonData_->display->IsForcus());

	commonData_->keyManager->Update();
	auto key = commonData_->keyManager->GetKeyStates();
	float deltaTime = engine_->GetDeltaTime();

	deltaTime_->CopyBuffer(&deltaTime, sizeof(float));

	if (key[Key::Debug1]) {
		SystemInitialize();
	}

	grid_->Update(debugCamera_->GetCenter());

	// ===================== 超えられない壁 =================================

	// UpdateGraphで使うので、パーティクルの更新より先に送る
	UpdateSpheres();

	particleSystem_.Update(computeContext_);

	bezierEditor_->Update();
	bezierEditor_->DrawWindow();
	pathProfileEditor_->Update();
	pathProfileEditor_->DrawWindow();

	// エディタの編集を反映する(Request は次の particleSystem_.Update で実行される)
	UpdatePathEmit();

	commonData_->display->DrawImGui();
	ImGuizmo::OriginalSetRect(commonData_->display.get());

	// Displayの描画の後に呼ぶ(Displayの上に曲線とギズモを重ねる)
	bezierEditor_->DrawViewport(debugCamera_.get(), commonData_->display.get());
	pathProfileEditor_->DrawViewport(debugCamera_.get(), commonData_->display.get());

	// ===================== 超えられない壁 =================================

	return nullptr;
}

void TestScene::Draw() {
	auto window = commonData_->window.get();
	auto display = commonData_->display.get();

	//パーティクルの描画
	{
		auto fence = computeContext_->MiddleExecute();
		directContext_->WaitFenceInCPU(fence);

		directContext_->SetRenderTarget(display);
		particleSystem_.Draw(directContext_);

		fence = directContext_->MiddleExecute();
		computeContext_->WaitFenceInCPU(fence);
	}

	directContext_->SetRenderTarget(display, false);

	grid_->SetCamera(debugCamera_.get());
	grid_->Draw(directContext_);

	// ↓↓↓ オブジェクト描画 ==============================================



	// ↑↑↑ オブジェクト描画 ==============================================

	display->ToTexture(directContext_);

	directContext_->SetRenderTarget(window);
	// ComputeShaderの実行順・割り当て。選択モードを開始するのでResourceRegistryより先に呼ぶ
	SHEngine::ComputeGraphRegistry::DrawImGui();
	// GPUBuffer・テクスチャの一覧
	SHEngine::ResourceRegistry::DrawImGui();
	engine_->DrawImGui();

	window->ToPresent(directContext_);
}

void TestScene::UpdateSpheres() {
#ifdef USE_IMGUI
	ImGui::Begin("Sphere");
	ImGui::Text("数: %d / %u", int(spheres_.size()), kMaxSphereCount);
	ImGui::BeginDisabled(spheres_.size() >= kMaxSphereCount);
	if (ImGui::Button("追加")) {
		spheres_.push_back({ { 0.0f, 0.0f, 0.0f }, 1.0f });
	}
	ImGui::EndDisabled();
	ImGui::SameLine();
	ImGui::BeginDisabled(spheres_.empty());
	if (ImGui::Button("すべて削除")) {
		spheres_.clear();
	}
	ImGui::EndDisabled();

	ImGui::DragFloat("ignoreSpeed", &sphereConfig_.ignoreSpeed, 0.01f);

	int eraseIndex = -1;
	for (int i = 0; i < int(spheres_.size()); ++i) {
		ImGui::PushID(i);
		ImGui::SeparatorText(std::format("Sphere {}", i).c_str());
		ImGui::DragFloat3("center", &spheres_[i].center.x, 0.05f);
		ImGui::DragFloat("radius", &spheres_[i].radius, 0.01f, 0.0f, FLT_MAX);
		if (ImGui::Button("削除")) {
			eraseIndex = i;
		}
		ImGui::PopID();
	}
	if (eraseIndex >= 0) {
		spheres_.erase(spheres_.begin() + eraseIndex);
	}
	ImGui::End();
#endif

	sphereConfig_.sphereCount = int(spheres_.size());
	sphereConfigBuffer_->CopyBuffer(&sphereConfig_, sizeof(sphereConfig_));
	if (!spheres_.empty()) {
		sphereBuffer_->CopyBuffer(spheres_.data(), sizeof(Sphere) * spheres_.size());
	}
}

void TestScene::UpdatePathEmit() {
	const std::vector<std::string> pathNames = bezierEditor_->GetPathNames();
	const std::vector<std::string> profileNames = pathProfileEditor_->GetProfileNames();

	// 未選択・削除された場合は先頭を使う
	auto keepValid = [this](std::string& current, const std::vector<std::string>& names) {
		if (std::find(names.begin(), names.end(), current) == names.end()) {
			current = names.empty() ? std::string() : names.front();
			pathEmitDirty_ = true;
		}
		};
	keepValid(pathName_, pathNames);
	keepValid(profileName_, profileNames);

	bool clearRequested = false;

#ifdef USE_IMGUI
	ImGui::Begin("PathEmit");

	auto combo = [this](const char* label, std::string& current, const std::vector<std::string>& names) {
		if (ImGui::BeginCombo(label, current.empty() ? "(なし)" : current.c_str())) {
			for (const std::string& name : names) {
				if (ImGui::Selectable(name.c_str(), name == current)) {
					current = name;
					pathEmitDirty_ = true;
				}
			}
			ImGui::EndCombo();
		}
		};
	combo("曲線", pathName_, pathNames);
	combo("部品構成", profileName_, profileNames);

	ImGui::Checkbox("編集に合わせて更新", &pathAutoUpdate_);
	if (ImGui::Button("配置")) {
		pathEmitDirty_ = true;
	}
	ImGui::SameLine();
	if (ImGui::Button("クリア")) {
		clearRequested = true;
	}

	ImGui::SeparatorText("設定");
	pathEmitDirty_ |= ImGui::DragFloat("パーティクルのスケール", &pathDesc_.particleScale, 0.0005f, 0.0f, 10.0f, "%.4f");
	int maxAttempts = int(pathDesc_.maxAttempts);
	if (ImGui::DragInt("引き直し回数 (連続)", &maxAttempts, 1.0f, 1, 256)) {
		pathDesc_.maxAttempts = uint32_t(std::max(maxAttempts, 1));
		pathEmitDirty_ = true;
	}
	int seed = int(pathDesc_.seed);
	if (ImGui::InputInt("乱数の種 (0 = 毎回ランダム)", &seed)) {
		pathDesc_.seed = uint32_t(std::max(seed, 0));
		pathEmitDirty_ = true;
	}

	ImGui::SeparatorText("結果");
	if (pathEmitted_) {
		ImGui::Text("使用: %u / %u", pathInfo_.continuousCount + pathInfo_.periodicCount, pathInfo_.capacity);
		ImGui::Text("連続 %u / 周期 %u", pathInfo_.continuousCount, pathInfo_.periodicCount);
		if (pathInfo_.truncated) {
			ImGui::TextColored(ImVec4(1.0f, 0.5f, 0.3f, 1.0f), "足りません (必要 %u)。後ろの部品を削りました", pathInfo_.requiredCount);
		}
		if (pathInfo_.skippedPartCount > 0) {
			ImGui::TextColored(ImVec4(1.0f, 0.8f, 0.3f, 1.0f), "テクスチャ/モデルが見つからない部品: %u (ログを参照)", pathInfo_.skippedPartCount);
		}
	} else {
		ImGui::TextDisabled("未配置");
	}

	ImGui::End();
#endif

	const BezierFrameLUT* lut = bezierEditor_->GetLUT(pathName_);
	const PathProfile* profile = pathProfileEditor_->GetProfile(profileName_);
	if (!lut || lut->IsEmpty() || !profile) {
		return;
	}

	SHEngine::ComputeTrigger* trigger = pathEmitter_->GetTrigger("Path");

	// 空の部品構成で設定すると、全パーティクルが余りとして隠される
	if (clearRequested) {
		if (Particle::PathEmit::SetupPathEmit(trigger, pathContainer_, *lut, PathProfile{}, textureManager_, modelManager_, pathDesc_, &pathInfo_)) {
			pathEmitter_->Request("Path");
		}
		pathAutoUpdate_ = false;	// すぐ配置し直さないように止める
		pathEmitDirty_ = false;
		pathEmitted_ = false;
		return;
	}

	const uint32_t pathRevision = bezierEditor_->GetRevision(pathName_);
	const uint32_t profileRevision = pathProfileEditor_->GetRevision(profileName_);
	if (pathAutoUpdate_ && (pathRevision != pathRevision_ || profileRevision != profileRevision_)) {
		pathEmitDirty_ = true;
	}
	if (!pathEmitDirty_) {
		return;
	}
	pathEmitDirty_ = false;
	pathRevision_ = pathRevision;
	profileRevision_ = profileRevision;

	if (Particle::PathEmit::SetupPathEmit(trigger, pathContainer_, *lut, *profile, textureManager_, modelManager_, pathDesc_, &pathInfo_)) {
		pathEmitter_->Request("Path");
		pathEmitted_ = true;
	}
}

void TestScene::Save() {
	BinaryManager bin;
	const std::string fileName = basePath_ + currentFileName_ + extension_;

	// ↓↓↓ 保存するデータ ==============================================

	// ↑↑↑ 保存するデータ ==============================================

	bin.Write(fileName);
}

void TestScene::Load() {
	BinaryManager bin;
	const std::string fileName = basePath_ + currentFileName_ + extension_;

	if (!bin.Boot(fileName)) {
		return;
	}

}
