#include "SpaceScene.h"
#include <algorithm>

SpaceScene::SpaceScene() {
	container_ = std::make_unique<SHEngine::BufferContainer>(32, "Root");
	deltaTime_ = container_->Create(BufferType::CBV, sizeof(float), 1, BufferNum::MatchSwapChain, "DeltaTime");
}

SpaceScene::~SpaceScene() {
	// ゲーム(調整値の保存を含む)を、参照先のImGuiWindowManager等より先に破棄する
	spaceGame_.reset();
}

void SpaceScene::Initialize() {
	const auto size = commonData_->display->GetTextureData()->GetSize();
	const Vector2 screenSize = { static_cast<float>(size.first), static_cast<float>(size.second) };

	postEffectContext_.Initialize(size.first, size.second);
	bloomEffect_.Initialize(engine_);
	bloomEffect_.SetMaskTexture(commonData_->display->GetTextureAllData()[1]->GetHandle());

	// 道作成用エディタ
	bezierEditor_ = std::make_unique<BezierEditor>();
	pathProfileEditor_ = std::make_unique<PathProfileEditor>(textureManager_, modelManager_, bezierEditor_.get());

	imguiManager_.Add([&]() {
		bezierEditor_->DrawImGui();
		}, "Bezier");
	imguiManager_.Add([&]() {
		pathProfileEditor_->DrawImGui();
		}, "PathProfile");
	imguiManager_.Add([&]() {
		gpuProfiler_.DrawImGui();
		}, "GpuProfiler");

	imguiManager_.PushGroup("PostEffect");
	imguiManager_.Add([&]() {
		bloomEffect_.DrawImGui();
		}, "Bloom");
	imguiManager_.PopGroup();

	if (!spaceGame_) {
		SpaceGame::InitElement init;
		init.engine = engine_;
		init.keyManager = commonData_->keyManager.get();
		init.imguiManager = &imguiManager_;
		init.bezierEditor = bezierEditor_.get();
		init.pathProfileEditor = pathProfileEditor_.get();
		init.bufferContainer = container_.get();
		init.transition = &commonData_->transition;
		spaceGame_ = std::make_unique<SpaceGame>(init);
	}

	spaceGame_->Initialize(screenSize);
}

std::unique_ptr<IScene> SpaceScene::Update() {
	commonData_->keyManager->Update();
	gpuProfiler_.Collect(computeContext_, directContext_);

	bezierEditor_->Update();
	pathProfileEditor_->Update();

	const float deltaTime = std::min(engine_->GetDeltaTime(), kMaxDeltaTime);
	deltaTime_->CopyBuffer(&deltaTime, sizeof(float));
	spaceGame_->Update(deltaTime);

#ifdef SH_DEBUG
	auto key = commonData_->keyManager->GetKeyStates();
	if (key[Key::Escape]) {
		commonData_->shutDown_ = true;
	}
	if (key[Key::Debug1]) {
		spaceGame_->Initialize(commonData_->display->GetSize());
	}
	if (key[Key::Debug12]) {
		commonData_->display->RequestScreenshot("SpaceScene/GameScreen");
	}
#endif

	return std::unique_ptr<IScene>();
}

void SpaceScene::Draw() {
	// パーティクル。Compute の結果を待ってから描画し、描画が終わるまで次の Compute を待たせる
	{
		auto fence = computeContext_->MiddleExecute();
		directContext_->WaitFenceInCPU(fence);

		// 背景はDisplayのClearColor(黒)で塗りつぶす
		DefaultPreDraw();
		spaceGame_->DrawParticle();

		fence = directContext_->MiddleExecute();
		computeContext_->WaitFenceInCPU(fence);
	}

	// MiddleExecute でコマンドリストが切り替わるので、クリアせずに設定し直す
	directContext_->SetRenderTarget(commonData_->display.get(), false);

	spaceGame_->Draw();

	commonData_->display.get()->ToTexture(directContext_);

	postEffectContext_.Begin(commonData_->display.get());
	bloomEffect_.Apply(&postEffectContext_);
	postEffectContext_.End();

	spaceGame_->DrawImGui();
	imguiManager_.DrawImGui();

	DefaultPostDraw();
}

void SpaceScene::DrawViewportImGui() {
	bezierEditor_->DrawViewport(spaceGame_->GetCamera(), commonData_->display.get());
	pathProfileEditor_->DrawViewport(spaceGame_->GetCamera(), commonData_->display.get());

	spaceGame_->DrawViewportImGui();
}
