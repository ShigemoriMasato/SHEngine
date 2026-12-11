#pragma once
#include <Scene/IScene.h>
#include <Camera/DebugCamera.h>
#include <Tool/Grid/Grid.h>
#include <Particle/ParticleSystem.h>
#include <Particle/EmitFunc/InnerModel.h>
#include <Particle/EmitFunc/PathEmit.h>

#include <Tool/CurveEditor/CurvePlayer.h>
#include <Tool/CurveEditor/CurveEditor.h>
#include <Tool/BezierEditor/BezierEditor.h>
#include <Tool/PathProfileEditor/PathProfileEditor.h>

#include <Compute/Graph/ComputeTrigger.h>
#include <Render/Buffer/ReadBackBuffer.h>

/// @brief 機能を試すためのテスト用シーン
class TestScene : public IScene {
public:

	TestScene();
	~TestScene();

	void Initialize() override;
	std::unique_ptr<IScene> Update() override;
	void Draw() override;

private:

	void SystemInitialize();

	struct Sphere {
		Vector3 center;
		float radius;
	};

	// PushAside/Sphere.CS.hlsl の Config (b1) と同じ並び
	struct Config {
		int sphereCount = 0;
		float ignoreSpeed = 0.0f;
	};

	// Sphereの作成・削除・編集 (ImGui)。sphereConfig_.sphereCountを更新してGPUへ送る
	void UpdateSpheres();

	// 曲線 + 部品構成でのパーティクル配置 (ImGui で選択)。選択・曲線・部品構成が変わったら設定し直して実行する
	void UpdatePathEmit();

	void Save();
	void Load();

	std::unique_ptr<DebugCamera> debugCamera_;
	std::unique_ptr<Camera> gameCamera_;
	Camera orthoCamera_;
	std::unique_ptr<Grid> grid_;
	std::unique_ptr<BezierEditor> bezierEditor_;
	std::unique_ptr<PathProfileEditor> pathProfileEditor_;

	std::unique_ptr<SHEngine::BufferContainer> container_ = std::make_unique<SHEngine::BufferContainer>(32, "Root");

	ParticleSystem particleSystem_{ 8388608, true, container_.get()};
	Particle::Emitter* emitter_ = nullptr;

	SHEngine::GPUBuffer* deltaTime_ = nullptr;	// CBV float

	// Sphere。GPU側のバッファはkMaxSphereCount個分を確保し、先頭からspheres_.size()個だけ送る
	static constexpr uint32_t kMaxSphereCount = 64;
	std::vector<Sphere> spheres_;
	Config sphereConfig_;
	SHEngine::GPUBuffer* sphereBuffer_ = nullptr;		// SRV Sphere x kMaxSphereCount
	SHEngine::GPUBuffer* sphereConfigBuffer_ = nullptr;	// CBV Config

	// 曲線 + 部品構成 (Particle/EmitFunc/Path/*.CS.hlsl)
	static constexpr int kPathParticleCount = 1024 * 1024;
	Particle::Emitter* pathEmitter_ = nullptr;
	SHEngine::BufferContainer* pathContainer_;
	std::string pathName_;			// BezierEditor の曲線の名前
	std::string profileName_;		// PathProfileEditor の部品構成の名前
	uint32_t pathRevision_ = UINT32_MAX;	// 最後に設定したときの曲線の Revision (変わったら設定し直す)
	uint32_t profileRevision_ = UINT32_MAX;
	bool pathAutoUpdate_ = true;	// 編集に合わせて設定し直す
	bool pathEmitDirty_ = false;	// 次の UpdatePathEmit で設定し直す
	Particle::PathEmit::Desc pathDesc_;
	Particle::PathEmit::Info pathInfo_;
	bool pathEmitted_ = false;

	Vector3 testParam_;
	float testParam2_ = 0.0f;

private:

	char currentFileName_[256] = "";
	const std::string basePath_ = "Game/StageConfig/";
	const std::string extension_ = ".bin";

	std::vector<std::string> fileList_ = {};

	
};
