#pragma once
#include <Space/SpaceGame/Zone/IZoneEvent.h>

/// @brief 列車のゾーン。今は中身が無く、Interactするとすぐ終わる
class TrainZone : public IZoneEvent {
public:

	void Initialize(ZoneContext& context) override;
	ZoneEventResult Update(float deltaTime) override;

private:

	ZoneContext* context_ = nullptr;
};
