#include "SHEngine.h"
#include <Utility/CreateDump.h>
#include <Render/Screen/IDisplay.h>
#include <Render/Buffer/ReadBackBuffer.h>
#include <Compute/ComputeObject.h>
#include <Render/Font/Text.h>
#include <Render/Renderer.h>
#include <Render/MeshRenderer.h>
#include <Tool/DecoEditor/Data/decoObjectController.h>
#include <Render/PostEffect/PostEffectContext.h>
#include <Render/Buffer/ResourceRegistry.h>
#include <Compute/Graph/ComputeGraph.h>

#pragma comment(lib, "Dbghelp.lib")

using namespace SHEngine;

static LONG WINAPI ClashHandler(EXCEPTION_POINTERS* pExceptionPointers) {
	Func::CreateDump(pExceptionPointers);
	return EXCEPTION_EXECUTE_HANDLER;
}

SHEngine::Engine::~Engine() {
	// GPUの処理がすべて終わるのを待つ。以降、解放待ちのリソースは安全に解放できる
	if (directCmdContext_) {
		directCmdContext_->StopGPU();
	}
	if (computeCmdContext_) {
		computeCmdContext_->StopGPU();
	}

	ResourceRegistry::SetTextureManager(nullptr);
	ResourceRegistry::SetModelManager(nullptr);
	PostEffectContext::StaticFinalize();
	// COM終了より前に破棄する(内部でMFShutdownを呼ぶため)
	Sound::SetAudioEngine(nullptr);
	audioEngine_.reset();
	imGuiWrapper_->Finalize();
	CoUninitialize();
}

void Engine::Initialize(HINSTANCE hInstance) {
	SetUnhandledExceptionFilter(ClashHandler);

	logger_ = GetLogger("Engine");
	logger_->info("Begin Engine Initialize");

	CoInitializeEx(nullptr, COINIT_MULTITHREADED);

	// 生成順に依存関係があるので、入れ替えるときは注意(Device → CommandContext → 各マネージャ → 各クラスへの static 設定)
	device_ = std::make_unique<DXDevice>();
	device_->Initialize();

	directCmdContext_ = std::make_unique<DirectCommandContext>();
	directCmdContext_->Initialize(device_.get());

	computeCmdContext_ = std::make_unique<ComputeCommandContext>();
	computeCmdContext_->Initialize(device_.get());

	textureManager_ = std::make_unique<TextureManager>();
	textureManager_->Initialize(device_.get());
	ResourceRegistry::SetTextureManager(textureManager_.get());

	fontLoader_ = std::make_unique<FontLoader>();
	fontLoader_->Initialize(textureManager_.get());

	modelManager_ = std::make_unique<ModelManager>();
	modelManager_->Initialize(textureManager_.get());
	ResourceRegistry::SetModelManager(modelManager_.get());

	input_ = std::make_unique<Input>();
	input_->Initialize(hInstance);

	shelfManager_ = std::make_unique<PSO::ShelfManager>(device_.get());

	psoEditor_ = std::make_unique<PSO::Editor>();
	psoEditor_->Initialize(device_.get(), shelfManager_.get());

	csPsoManager_ = std::make_unique<PSO::CSPSOManager>();
	csPsoManager_->Initialize(device_.get(), shelfManager_.get());

	psoManagerForMS_ = std::make_unique<PSO::ManagerMSType>(device_.get(), shelfManager_.get());
	psoManagerForMS_->Initialize();

	Screen::IDisplay::SetDevice(device_.get());
	ReadBackBuffer::SetDevice(device_.get());
	Renderer::SetPSOEditor(psoEditor_.get(), device_->GetSRVManager()->GetStartPtr());
	MeshRenderer::SetPSOEditor(psoManagerForMS_.get(), device_->GetSRVManager()->GetStartPtr());
	GPUBuffer::SetDevice(device_.get());
	Text::SetFontLoader(fontLoader_.get());
	ComputeObject::StaticInitialize(csPsoManager_.get(), device_->GetSRVManager()->GetStartPtr());
	ComputeGraphRegistry::StaticInitialize(csPsoManager_.get());
	audioEngine_ = std::make_unique<AudioEngine>();
	Sound::SetAudioEngine(audioEngine_.get());
	PostEffectContext::StaticInitialize(this);

#ifdef SH_RELEASE
	shelfManager_->CompileAllShader();
#endif

	fpsObserver_ = std::make_unique<FPSObserver>();

	hInstance_ = hInstance;

	frameCounter_.Initialize();

	Decorate::ObjController::Initialize(device_.get());
}

bool Engine::IsLoop() {
	while (PeekMessage(&msg_, nullptr, 0, 0, PM_REMOVE)) {
		TranslateMessage(&msg_);
		DispatchMessage(&msg_);
	}
	return msg_.message != WM_QUIT;
}

void Engine::BeginFrame() {
	fpsObserver_->TimeAdjustment();
	directCmdContext_->BeginFrame();
	computeCmdContext_->BeginFrame();
	input_->Update();
	psoEditor_->FrameInitialize();
	audioEngine_->Update();
	// 解放待ちのGPUBuffer(リソース・SRV/UAV)を1フレーム進める
	device_->GetDeferredReleaseQueue()->Update();
	if (imGuiWrapper_) {
		imGuiWrapper_->NewFrame();
		imguiDrew_ = false;
	}
}

void Engine::PostDraw() {
	if (!imguiDrew_) {
		imGuiWrapper_->EndFrame();
		imguiDrew_ = true;
	}

	frameCounter_.Update();
}

void SHEngine::Engine::ImGuiActivate(Screen::WindowsAPI* window) {
	imGuiWrapper_ = std::make_unique<ImGuiWrapper>();
	imGuiWrapper_->Initialize(device_.get(), directCmdContext_.get(), window);
	imGuiWrapper_->NewFrame();
}

void SHEngine::Engine::EditImGuiIni(std::string fileName) {
#ifdef USE_IMGUI

	if (!imGuiWrapper_) {
		return;
	}

	auto& io = ImGui::GetIO();
	imguiIniFilePath_ = ("Assets/ImGui/" + fileName + ".ini");
	io.IniFilename = imguiIniFilePath_.c_str();

#endif
}

void SHEngine::Engine::DrawImGui() {
	if (imGuiWrapper_) {
		imGuiWrapper_->Render(directCmdContext_->GetCommandList());
	}
}
