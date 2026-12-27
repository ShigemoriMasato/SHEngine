#pragma once
#include <Particle/ParticleSystem.h>
#include <Utility/Vector.h>
#include <memory>
#include <string>

class BinaryManager;

/// @brief ミニゲーム「突っ切る」のミニチュア。赤い壁・青い壁2枚・金色の瓦礫の輪・漂う破片を、立方体の粒で組む。
/// 出ていないときは粒が散っていて、出すと集まって形になる。いつ出すかは RubbleDashGate が決める。
/// 形はシェーダー (Miniature.CS.hlsl) が半径 1 の大きさで持ち、調整値の radius 倍して置く
class RubbleDashMiniature {
public:

	/// @param container バッファの作成先 (非所有)。他の ParticleSystem と共有しないこと
	RubbleDashMiniature(SHEngine::BufferContainer* container, ICC* icc);

	/// @brief 散った状態に戻す
	void Reset() { gather_ = 0.0f; }
	/// @param origin 床の中心 (ワールド)
	void Update(float deltaTime, const Vector3& origin, bool visible);
	/// @brief 粒の計算を Compute へ積む。見えていない間は何もしない
	void UpdateParticle(ICC* icc);
	void SetCamera(const Camera* camera) { particle_.SetCamera(camera); }
	void Draw(DCC* dcc);

	bool SaveData() const;
	bool LoadData();
	void DrawImGui();

private:

	/// @brief 調整値
	struct Data {
		static constexpr uint32_t kVersion = 1;
		static inline const std::string kFileName = "RubbleDashMiniature.bin";

		float radius = 30.0f;			// 全体の大きさ。壁も輪も粒も、まとめて変わる
		float yaw = -0.75f;				// [rad] 壁のある向き。0 で +Z、正で +X へ回る
		float gatherSeconds = 2.2f;		// 集まりきるまでの秒数

		void Save(BinaryManager& manager) const;
		bool Load(BinaryManager& manager);
		void Validate();
	};

	/// @brief Miniature.CS.hlsl の Miniature と同じ並び
	struct GPUConfig {
		Vector3 origin;
		float radius;

		float yaw;
		float gather;
		float seconds;
		float padding;
	};
	static_assert(sizeof(GPUConfig) == 32, "Miniature.CS.hlsl の Miniature と合わせる");

	Data data_;
	ParticleSystem particle_;
	SHEngine::GPUBuffer* configBuffer_ = nullptr;

	Vector3 origin_;
	float gather_ = 0.0f;	// 集まった割合 (0: 散って見えない / 1: 形になった)
	float time_ = 0.0f;
};
