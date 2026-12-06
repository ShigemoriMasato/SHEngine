#include "TrainZone.h"

void TrainZone::Initialize(ZoneContext& context) {
	context_ = &context;
}

ZoneEventResult TrainZone::Update([[maybe_unused]] float deltaTime) {
	// 中身が無いので、開始の次のフレームで終わる(Continue を返し続けると他のゾーンが使えなくなる)
	return ZoneEventResult::Finish;
}
