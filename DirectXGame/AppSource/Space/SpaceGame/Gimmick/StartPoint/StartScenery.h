#pragma once
#include <Particle/ParticleSystem.h>
#include <Particle/ParticleWave.h>
#include <Particle/EmitFunc/PathEmit.h>
#include <Particle/EmitFunc/FieldEmit.h>
#include <Bezier/BezierFollower.h>
#include <Tool/BezierEditor/BezierEditor.h>
#include <Tool/PathProfileEditor/PathProfileEditor.h>
#include <AreaTrigger/AreaTriggerSystem.h>
#include <Utility/Vector.h>
#include <array>
#include <memory>
#include <string>

class BinaryManager;

/// @brief スタート地点の橋の周りの演出。壁が道(橋)になった後に、
///   - 線路 : ベジエ "StartTrain" に沿って、部品構成 "StartTrain" の形にパーティクルを並べる (PathEmit)
///   - 汽車 : モデルの内部にパーティクルを詰めた車両 (InnerModel) を、線路に沿って走らせる (BezierFollower)
///   - 地面 : XZ 平面に敷き詰めたパーティクル (FieldEmit) が、エリアトリガー "StartTrain" に入ると
///            入った位置から波打ちながら広がり、出ると狭まって消える (ParticleWave)
/// 汽車もエリアの中にいる間だけ走り、出ると減速して止まる
/// 線路・汽車・地面は同じ ParticleSystem から出すので、波はどれにもかかる
class StartScenery {
public:

	// ---- パーティクル数 ----
	static constexpr uint32_t kRailParticleCount = 1024 * 1024;	// 線路
	static constexpr uint32_t kCarParticleCount = 1024 * 128;	// 車両 1 両
	static constexpr uint32_t kMaxCarCount = 4;					// 車両の数の上限
	static constexpr uint32_t kFieldParticleCount = 1024 * 1024;// 地面
	/// @brief 全体で使うパーティクル数。particle はこれ以上の大きさで作る
	static constexpr uint32_t kParticleCount = kRailParticleCount + kCarParticleCount * kMaxCarCount + kFieldParticleCount;

	/// @param particle 線路・汽車・地面を出す ParticleSystem。プール全体に波をかけるので、専用のものを渡す
	///                 (isCube = false のビルボード, 大きさ kParticleCount 以上)
	/// @param container 処理で使う GPUBuffer の作成先 (StartPoint のコンテナ)
	StartScenery(ParticleSystem* particle, ICC* icc,
		BezierEditor* bezierEditor, PathProfileEditor* pathProfileEditor,
		SHEngine::BufferContainer* container, AreaTriggerSystem* areaTrigger);

	void Initialize(SHEngine::TextureManager* textureManager, SHEngine::ModelManager* modelManager);

	/// @brief AreaTriggerSystem::Update より後に呼ぶ
	/// @param playerPosition プレイヤーのワールド座標 (波の中心に使う)
	/// @param active 演出を有効にするか (壁が道になっている間 true)。false ならエリアの中でも波は狭まり、汽車は止まる
	void Update(float deltaTime, const Vector3& playerPosition, bool active);

	/// @brief 調整値を保存する / 読み込む (Compiled/Binary/StartScenery.bin)
	/// @note Initialize の後に読み込んだ場合は、線路・汽車・地面を並べ直す
	bool SaveData() const;
	bool LoadData();

	void DrawImGui();

private:

	/// @brief 線路の配置を (曲線・部品構成から) 設定し直して実行する
	void SetupRailEmit();
	/// @brief 地面の配置を設定し直して実行する
	void SetupFieldEmit();
	/// @brief 車両のモデルの内部に配置し直して実行する
	void SetupTrainEmit();

	/// @brief 線路・車両のエミッターの親行列を更新する
	void ApplyMatrices();

	/// @brief 汽車の調整値
	struct TrainConfig {
		std::string modelName;				// 車両のモデル (ModelManager の名前)。空なら立方体
		uint32_t carCount = 3;				// 車両の数 (kMaxCarCount まで)
		float carSpacing = 3.0f;			// 車両の間隔 (曲線に沿った距離) [m]
		float carScale = 1.0f;				// 車両のモデルのスケール
		float carHeight = 0.5f;				// 曲線からの高さ [m]
		bool flipForward = false;			// モデルの前後を反転する (モデルの -Z を進む向きにする)
		float particleScale = 0.03f;		// 車両の粒のスケール
		Vector4 color = { 0.9f, 0.9f, 0.9f, 1.0f };
		BezierFollower::Config follower;
	};

	/// @brief 調整値。実行中状態は含めない
	struct Data {
		// v2: 波の speed を削除し、damping を cycles に置き換え (v1 も読める)
		// v3: train.flipForward を末尾に追加 (v1, v2 も読める)
		static constexpr uint32_t kVersion = 3;
		static inline const std::string kFileName = "StartScenery.bin";

		// ---- 線路 ----
		Vector3 railPosition = { 0.0f, 0.0f, 0.0f };	// 線路と汽車の親行列の平行移動成分
		Particle::PathEmit::Desc railDesc;

		// ---- 汽車 ----
		TrainConfig train;

		// ---- 地面 ----
		Particle::FieldEmit::Desc fieldDesc;
		ParticleWave::Config wave;

		void Save(BinaryManager& manager) const;
		bool Load(BinaryManager& manager);
		void Validate();
	};


	const std::string bezierName_ = "StartTrain";
	const std::string pathProfileName_ = "StartTrain";

	AreaTriggerSystem* areaTrigger_ = nullptr;
	BezierEditor* bezierEditor_ = nullptr;
	PathProfileEditor* pathProfileEditor_ = nullptr;
	SHEngine::TextureManager* textureManager_ = nullptr;
	SHEngine::ModelManager* modelManager_ = nullptr;

	Data data_;

	// ---- Particle ----
	SHEngine::BufferContainer* container_ = nullptr;

	Particle::Emitter* railEmitter_ = nullptr;
	SHEngine::ComputeTrigger* railTrigger_ = nullptr;
	Particle::PathEmit::Info railInfo_;

	std::array<Particle::Emitter*, kMaxCarCount> carEmitters_{};
	std::array<SHEngine::ComputeTrigger*, kMaxCarCount> carTriggers_{};

	Particle::Emitter* fieldEmitter_ = nullptr;
	SHEngine::ComputeTrigger* fieldTrigger_ = nullptr;
	Particle::FieldEmit::Info fieldInfo_;
	std::unique_ptr<ParticleWave> wave_;

	BezierFollower follower_;

	// ---- 実行中状態 (保存しない) ----
	bool inside_ = false;	// 演出が有効で、エリアの中にいる
	uint32_t pathRevision_ = 0;
	uint32_t profileRevision_ = 0;
};
