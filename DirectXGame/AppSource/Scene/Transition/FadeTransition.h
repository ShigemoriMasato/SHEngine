#pragma once
#include "ITransition.h"
#include <Render/Buffer/GPUBuffer.h>
#include <Utility/Vector.h>

/// @brief 画面全体を1色で塗りつぶす遷移
class FadeTransition final : public ITransition {
public:

	explicit FadeTransition(float coverSeconds = 0.6f, float revealSeconds = 0.8f, const Vector3& color = { 0.0f, 0.0f, 0.0f });

	void Apply(PostEffectContext* context, float cover) override;

private:

	/// @brief Fade.PS.hlsl の Data と同じ並び
	struct Data {
		Vector4 color;
		float t;
		float padding[3];
	};
	static_assert(sizeof(Data) == 32, "Fade.PS.hlsl の Data と合わせる");

	Vector3 color_;
	SHEngine::GPUBuffer buffer_;
};
