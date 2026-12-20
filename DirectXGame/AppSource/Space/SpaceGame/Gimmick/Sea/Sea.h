#pragma once
#include <Ocean/OceanSystem.h>
#include <Render/InstancedModelRenderer.h>
#include <Utility/Matrix.h>
#include <Utility/Vector.h>
#include <memory>
#include <string>
#include <vector>

class BinaryManager;

/// @brief クジラが暴れる粒の海。中心から広がって現れ、縁から消える。いつ出すかは WhaleShow が決める。
/// 水の動きを確かめるためのカプセル (試し用の物体) を、手で動かすか、跳ねさせることができる
class Sea {
public:

	/// @param container バッファの作成先 (非所有)
	explicit Sea(SHEngine::BufferContainer* container);

	/// @param sphere 試し用のカプセルを描くモデル (非所有)
	void Initialize(const ModelData* sphere);

	/// @brief 海の親行列 (行ベクトル v * M)。既定は単位行列。Update より前に呼ぶ
	/// @note 海は水平な円なので、親の回転とスケールは中心の位置にだけ効く
	void SetParentMatrix(const Matrix4x4& matrix) { parentMatrix_ = matrix; }
	/// @brief 静かなときの水面の中心を原点にする行列。海の上に何かを置くときは、これを親行列にする
	Matrix4x4 GetWorldMatrix() const;

	/// @param visible 海を出すか
	void Update(float deltaTime, bool visible);
	/// @brief 波と粒の計算を Compute へ積む
	void UpdateParticle(float deltaTime, ICC* icc) { ocean_.Update(deltaTime, icc); }

	void SetCamera(const Camera* camera) { ocean_.SetCamera(camera); }
	void DrawParticle(DCC* dcc) { ocean_.Draw(dcc); }
	/// @brief 試し用のカプセルの描画
	void Draw(DCC* dcc, const Camera* camera);

	/// @brief 水を動かす物体を足すときに使う。0 番は試し用のカプセルが使う
	OceanSystem& GetOcean() { return ocean_; }

	/// @brief 調整値を保存する / 読み込む (Compiled/Binary/Sea.bin)
	bool SaveData() const;
	bool LoadData();

	void DrawImGui();

private:

	static constexpr uint32_t kTestBodyIndex = 0;

	/// @brief 調整値。実行中状態は含めない
	struct Data {
		static constexpr uint32_t kVersion = 2;	// 1 は ocean.center がワールド座標だった
		static inline const std::string kFileName = "Sea.bin";

		OceanSystem::Config ocean;	// center は親から見た位置

		Data();
		void Save(BinaryManager& manager) const;
		bool Load(BinaryManager& manager);
		void Validate();
	};

	/// @brief 水の動きを確かめるためのカプセル。保存しない
	struct TestBody {
		bool enabled = false;
		Vector3 offset = { 0.0f, -6.0f, 0.0f };	// 海の中心からの位置
		float pitch = 0.0f;		// [rad] 正で頭が上がる
		float yaw = 0.0f;		// [rad] 0 で +Z
		float length = 14.0f;	// 両端の半球を除いた長さ
		float radius = 2.2f;

		// ---- 跳ねる ----
		float leapHeight = 9.0f;	// 水面から、体の中心が上がる高さ
		float leapDepth = 14.0f;	// 始まりと終わりの深さ
		float leapDistance = 34.0f;
		float leapGravity = 10.0f;
		bool leapLoop = false;
		bool isLeaping = false;
		float leapTime = 0.0f;
	};

	void UpdateTestBody(float deltaTime);

	Data data_;
	Matrix4x4 parentMatrix_ = Matrix4x4::Identity();
	OceanSystem ocean_;

	TestBody testBody_;
	std::unique_ptr<InstancedModelRenderer> testBodyRenderer_;
	std::vector<ModelInstance> testBodyInstances_;

	// ---- 実行中状態 (保存しない) ----
	bool alwaysVisible_ = false;	// いつでも出す (調整用)
	bool wasLeaping_ = false;
};
