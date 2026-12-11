#pragma once
#include <Area/AreaShape.h>
#include <Render/InstancedModelRenderer.h>
#include <Utility/Vector.h>
#include <cstdint>
#include <vector>

class Camera;
struct ModelData;

/// @brief AreaShape の輪郭を点線で描く(デバッグ・Editor用)。
/// 毎フレーム Begin → AddShape … → End の順に積み直す
class AreaLineRenderer {
public:

	static constexpr uint32_t kMaxInstanceCount = 32768;

	/// @param dotModel 点に使うモデル(非所有)
	void Initialize(const ModelData* dotModel);

	void Begin();
	/// @brief 形状の輪郭を点線として積む。Begin と End の間で呼ぶ
	void AddShape(const AreaShape& shape, const Vector4& color);
	/// @brief 積んだ点をGPUへ転送する
	void End();

	void Draw(DCC* dcc, const Camera* camera);

	uint32_t GetDotCount() const { return static_cast<uint32_t>(instances_.size()); }

private:

	static constexpr int kMaxDotsPerLine = 512;
	static constexpr float kDotSpacing = 0.5f;
	static constexpr float kDotRadius = 0.05f;

	void AddLineDots(const AreaLine& line, const Vector4& color);
	void AddDot(const Vector3& position, const Vector4& color);

	std::unique_ptr<InstancedModelRenderer> renderer_;
	std::vector<ModelInstance> instances_;
	std::vector<AreaLine> lineBuffer_;
	float modelRadius_ = 0.5f;
};
