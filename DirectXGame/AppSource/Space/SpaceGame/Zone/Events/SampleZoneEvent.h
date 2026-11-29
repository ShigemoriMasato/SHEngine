#pragma once
#include <Space/SpaceGame/Zone/IZoneEvent.h>

/// @brief 動作確認用のイベント。ImGuiに経過時間を出し、
/// もう一度Interactするかゾーンの外へ出ると終わる。ボタンでゾーン自体を破壊できる
class SampleZoneEvent : public IZoneEvent {
public:

	void Initialize(ZoneContext& context) override;
	ZoneEventResult Update(float deltaTime) override;
	void DrawImGui() override;

private:

	ZoneContext* context_ = nullptr;
	float elapsed_ = 0.0f;
	bool finishRequested_ = false;
};
