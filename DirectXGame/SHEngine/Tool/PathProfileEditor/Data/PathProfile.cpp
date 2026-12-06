#include "PathProfile.h"
#include <algorithm>
#include <cmath>

namespace {
	/// @brief 周期部品の個数の上限(設定ミスで極端な数になるのを防ぐ)
	constexpr uint32_t kMaxInstanceCount = 1u << 20;
	constexpr float kMinInterval = 0.001f;
}

void PathPartRange::Resolve(float length, float& outBegin, float& outEnd) const {
	length = std::max(length, 0.0f);
	outBegin = std::clamp(begin, 0.0f, length);
	outEnd = followLength ? length : std::clamp(end, outBegin, length);
}

bool PathPartTransform::operator==(const PathPartTransform& other) const {
	return offset == other.offset && rotation == other.rotation && scale == other.scale;
}

bool PathPartParticle::operator==(const PathPartParticle& other) const {
	return perMeter == other.perMeter && perInstance == other.perInstance && color == other.color;
}

uint32_t PathPart::GetInstanceCount(float length) const {
	if (type != PathPartType::kPeriodic || periodic.interval < kMinInterval) {
		return 0;
	}
	float begin = 0.0f;
	float end = 0.0f;
	range.Resolve(length, begin, end);
	const float first = begin + std::max(periodic.startOffset, 0.0f);
	if (first > end) {
		return 0;
	}
	const float count = std::floor((end - first) / periodic.interval) + 1.0f;
	return static_cast<uint32_t>(std::min(count, static_cast<float>(kMaxInstanceCount)));
}

float PathPart::GetInstancePosition(uint32_t index, float length) const {
	float begin = 0.0f;
	float end = 0.0f;
	range.Resolve(length, begin, end);
	return begin + std::max(periodic.startOffset, 0.0f) + periodic.interval * static_cast<float>(index);
}

uint32_t PathPart::GetParticleCount(float length) const {
	if (!enabled) {
		return 0;
	}
	switch (type) {
	case PathPartType::kContinuous: {
		float begin = 0.0f;
		float end = 0.0f;
		range.Resolve(length, begin, end);
		return static_cast<uint32_t>(std::max(std::round((end - begin) * particle.perMeter), 0.0f));
	}
	case PathPartType::kPeriodic:
		return GetInstanceCount(length) * particle.perInstance;
	default:
		return 0;
	}
}

float PathPart::GetParticlesPerMeter() const {
	if (!enabled || !range.followLength) {
		return 0.0f;
	}
	switch (type) {
	case PathPartType::kContinuous:
		return std::max(particle.perMeter, 0.0f);
	case PathPartType::kPeriodic:
		return periodic.interval < kMinInterval ? 0.0f : static_cast<float>(particle.perInstance) / periodic.interval;
	default:
		return 0.0f;
	}
}

uint32_t PathProfile::GetParticleCount(float length) const {
	uint64_t total = 0;
	for (const PathPart& part : parts) {
		total += part.GetParticleCount(length);
	}
	return static_cast<uint32_t>(std::min<uint64_t>(total, UINT32_MAX));
}

const char* ToString(PathPartType type) {
	switch (type) {
	case PathPartType::kContinuous: return "連続";
	case PathPartType::kPeriodic: return "周期";
	default: return "不明";
	}
}
