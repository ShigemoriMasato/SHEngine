#include "FadeTransition.h"

FadeTransition::FadeTransition(float coverSeconds, float revealSeconds, const Vector3& color)
	: ITransition(coverSeconds, revealSeconds)
	, color_(color)
	, buffer_(BufferType::CBV, sizeof(Data)) {
	buffer_.SetName("FadeTransition");
}

void FadeTransition::Apply(PostEffectContext* context, float cover) {
	// 始まりと終わりをなめらかにする
	const Data data = { { color_.x, color_.y, color_.z, 1.0f }, cover * cover * (3.0f - 2.0f * cover), {} };
	buffer_.CopyBuffer(&data, sizeof(data));

	DCC* dcc = context->GetDCC();
	SHEngine::Screen::IDisplay* source = context->GetSource();
	SHEngine::Screen::IDisplay* destination = context->GetDestination();
	source->ToTexture(dcc);

	SHEngine::Renderer* renderer = context->GetRenderer();
	renderer->ResetGPUBuffers();
	renderer->SetVS("PostEffect/PostEffect.VS.hlsl");
	renderer->SetPS("PostEffect/Fade.PS.hlsl");
	renderer->SetPSBuffers(BufferType::CBV, 0, { context->GetSourceIndex(), &buffer_ });
	renderer->SetUseTexture(true);
	renderer->SetSampler(SHEngine::PSO::SamplerID::ClampClamp_MinMagNearest);

	dcc->SetRenderTarget(destination);
	renderer->Draw(dcc);
	destination->ToTexture(dcc);
	context->Toggle();
}
