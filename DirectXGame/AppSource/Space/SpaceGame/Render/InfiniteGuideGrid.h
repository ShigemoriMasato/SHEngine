#pragma once
#include <Render/InstancedModelRenderer.h>
#include <Utility/Vector.h>
#include <cstdint>
#include <vector>

class Camera;

/// @brief 何も無い空間で移動が分かるよう、目印の小さな球を格子状に並べる(デバッグ用, 保存しない)。
/// 格子は中心(プレイヤー)周辺のスナップ位置からの相対範囲だけ配置し、移動に追従して並べ直すことで、
/// 範囲は有限のまま無限に続いて見せる
class InfiniteGuideGrid {
public:

	static constexpr int kHalfCountXZ = 15;	// XZ方向に -15～15 の31個
	static constexpr int kHalfCountY = 3;	// Y方向に -3～3 の7個
	static constexpr uint32_t kMaxCount =
		(kHalfCountXZ * 2 + 1) * (kHalfCountXZ * 2 + 1) * (kHalfCountY * 2 + 1);

	/// @param model 目印に使うモデル(ModelManager所有, 非所有)
	/// @param container バッファを格納するコンテナ(非所有)
	void Initialize(const ModelData* model, SHEngine::BufferContainer* container);

	/// @brief center を格子間隔でスナップした点を中心に並べ直す
	void Update(const Vector3& center, const Vector3& cameraPosition);

	void Draw(DCC* dcc, const Camera* camera);
	void DrawImGui();

	void SetVisible(bool visible) { visible_ = visible; }
	bool IsVisible() const { return visible_; }

private:

	std::unique_ptr<InstancedModelRenderer> renderer_;
	std::vector<ModelInstance> instances_;

	SHEngine::GPUBuffer* cameraBuffer_ = nullptr;	// PS b1

	bool visible_ = true;
	float spacing_ = 10.0f;		// 格子間隔(ワールド単位, 0.5～1000)
	float radius_ = 0.08f;		// 目印の半径(ワールド単位, 0.01～10)
	Vector4 color_ = { 0.4f, 0.4f, 0.4f, 1.0f };
};
