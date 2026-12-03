#pragma once
#include <Particle/ParticleSystem.h>
#include <Particle/EmitFunc/PathEmit.h>
#include <Tool/BezierEditor/BezierEditor.h>
#include <Tool/PathProfileEditor/PathProfileEditor.h>
#include <Utility/Vector.h>
#include <memory>
#include <string>

class BinaryManager;

class StartPoint {
public:

	StartPoint(ParticleSystem* cubeParticle, ICC* icc, BezierEditor* bezierEditor, PathProfileEditor* pathProfileEditor, SHEngine::BufferContainer* parent);

	void Initialize(SHEngine::TextureManager* textureManager, SHEngine::ModelManager* modelManager);

	void Update();

	void Hit(Vector3 playerPosition);

	/// @brief Data を保存する / 読み込む (Assets/Binary/StartPoint.bin)
	bool SaveData() const;
	bool LoadData();

	/// @brief エミッターの位置(parentMatrix の平行移動成分)などを編集する
	void DrawImGui();

private:

	/// @brief data_.emitterPosition をエミッターの parentMatrix に反映する
	void ApplyParentMatrix();

	/// @brief PathEmitのデータを挿入する
	void SetupPathEmit(SHEngine::TextureManager* textureManager, SHEngine::ModelManager* modelManager);

	struct HitConfig {
		Vector3 hitPosition;
		float colorRadius = 10.0f;

		float stressRatio = 0.5f;      // stressを与えられる割合
		float stressRadius = 100.0f;     // stressを与えない範囲(ワールド単位)
		float stressMax = 3.0f;        // stressの最大の強さ
	};

	/// @brief StartPoint の調整値。実行中状態(エミッター・LUT等)は含めない
	struct Data {
		static constexpr uint32_t kVersion = 1;
		static inline const std::string kFileName = "StartPoint.bin";

		uint32_t wallSize[2] = { 1024, 256 };
		Vector4 wallColor = { 0.5f, 0.5f, 0.5f, 1.0f };

		// ---- エミッター ----
		Vector3 emitterPosition = { 0.0f, 0.0f, 0.0f };	// parentMatrix の平行移動成分
		HitConfig hitConfig; // プレイヤーが当たったときの stress の強さなど

		// ---- ベジエの道 ----
		Particle::PathEmit::Desc pathDesc;

		void Save(BinaryManager& manager) const;
		bool Load(BinaryManager& manager);
		void Validate();
	};

	static constexpr uint32_t kParticleCount = 1024 * 256;

	const std::string bezierName_ = "StartPoint";
	const std::string pathProfileName_ = "StartPoint";
	Data data_;

#ifndef SH_RELEASE
	SHEngine::TextureManager* textureManager_ = nullptr;
	SHEngine::ModelManager* modelManager_ = nullptr;

	uint32_t pathRevision_ = 0;
	uint32_t profileRevision_ = 0;
#endif
	Particle::PathEmit::Info pathDebugInfo_;

	// ---- Buffer ----
	SHEngine::GPUBuffer* wallSizeBuffer_ = nullptr;
	SHEngine::GPUBuffer* hitConfigBuffer_ = nullptr;
	SHEngine::GPUBuffer* wallColorBuffer_ = nullptr;

	// ---- Particle ----
	SHEngine::BufferContainer* container_ = nullptr;
	Particle::Emitter* emitter_ = nullptr;

	SHEngine::ComputeTrigger* initializeTrigger_ = nullptr;
	SHEngine::ComputeTrigger* wallUpdate_ = nullptr;
	SHEngine::ComputeTrigger* brokenTrigger_ = nullptr;
	SHEngine::ComputeTrigger* roadUpdate_ = nullptr;
	SHEngine::ComputeTrigger* hitTrigger_ = nullptr;

	// ---- エディタ ----
	BezierEditor* bezierEditor_ = nullptr;
	PathProfileEditor* pathProfileEditor_ = nullptr;

};
