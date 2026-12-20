#pragma once
#include <Assets/Model/ModelData.h>
#include <Render/Buffer/BufferContainer.h>
#include <Render/Renderer.h>
#include <Utility/Matrix.h>
#include <memory>
#include <string>
#include <vector>

class Camera;

/// @brief ボーンで変形するモデルを1体描画する。変形は頂点シェーダー (Game/Actor/SkinnedModel.VS.hlsl) で行う
/// @note 姿勢は SkeletonAnimator で計算したものを渡す
class SkinnedModelRenderer {
public:

	/// @param container バッファの作成先 (非所有)
	/// @param model 非所有
	SkinnedModelRenderer(SHEngine::BufferContainer* container, const ModelData* model);

	/// @param palette SkeletonAnimator::GetPalette
	void SetPose(const std::vector<Matrix4x4>& palette);
	void SetWorldMatrix(const Matrix4x4& world);

	/// @brief PixelShaderを差し替える。入力は SkinnedModel.VS.hlsl の出力と揃える
	/// @note b0 はマテリアル (ActorModel.PS.hlsl の Material と同じ) で予約済み
	void SetPS(const std::string& shaderName);
	void SetPSBuffer(BufferType type, int registerNumber, SHEngine::GPUBuffer* buffer);

	void Draw(DCC* dcc, const Camera* camera);

private:

	SHEngine::GPUBuffer* paletteBuffer_ = nullptr;
	SHEngine::GPUBuffer* worldBuffer_ = nullptr;
	std::vector<std::unique_ptr<SHEngine::Renderer>> renderers_;
};
