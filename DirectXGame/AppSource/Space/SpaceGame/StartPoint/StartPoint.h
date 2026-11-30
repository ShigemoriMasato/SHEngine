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

	StartPoint(ParticleSystem* cubeParticle, ICC* icc, SHEngine::TextureManager* textureManager, SHEngine::ModelManager* modelManager);

	/// @brief Data を保存する / 読み込む (Assets/Binary/StartPoint.bin)
	bool SaveData() const;
	bool LoadData();

	/// @brief エミッターの位置(parentMatrix の平行移動成分)などを編集する
	void DrawImGui();

private:

	/// @brief data_.emitterPosition をエミッターの parentMatrix に反映する
	void ApplyParentMatrix();

	/// @brief StartPoint の調整値。実行中状態(エミッター・LUT等)は含めない
	struct Data {
		static constexpr uint32_t kVersion = 1;
		static inline const std::string kFileName = "StartPoint.bin";

		float wallSize = 1.0f;

		// ---- エミッター ----
		Vector3 emitterPosition = { 0.0f, 0.0f, 0.0f };	// parentMatrix の平行移動成分

		// ---- ベジエの道 ----
		std::string pathName;		// BezierEditor の曲線の名前 (Assets/Binary/BezierPath/<名前>.bin)
		std::string profileName;	// PathProfileEditor の部品構成の名前 (Assets/Binary/PathProfile/<名前>.bin)
		Particle::PathEmit::Desc pathDesc;

		void Save(BinaryManager& manager) const;
		bool Load(BinaryManager& manager);
		void Validate();
	};

	static constexpr int kParticleCount = 1024;

	Data data_;

	Particle::Emitter* emitter_ = nullptr;

	// ---- エディタ ----
	std::unique_ptr<BezierEditor> bezierEditor_;
	std::unique_ptr<PathProfileEditor> pathProfileEditor_;

};
