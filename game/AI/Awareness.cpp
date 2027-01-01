#include <algorithm>
#include <utility>
#include "Awareness.h"
#include "cdc/dtp/lookat.h"
#include "cdcMath/VectorInlines.h"

using namespace cdc;

bool SightShape::Contains(const Matrix& eye, VectorArg point) const {
	float along[3];
	for (int i = 0; i < 3; i++) {
		along[i] = 0.f;
		for (int j = 0; j < 3; j++)
			along[i] += eye.m[i][j] * (point.vec128[j] - eye.m[3][j]);
	}
	const float depth = -along[1];
	if (!(range > 0.f) || !(depth >= 0.f && depth <= range))
		return false;
	const float t = depth / range;
	auto at = [t](float close, float far) { return close + (far - close) * t; };
	const float half = 0.5f * at(nearWidth, farWidth);
	return along[0] >= -half && along[0] <= half && along[2] <= at(nearUp, farUp) && along[2] >= -at(nearDown, farDown);
}

float dtp::ReactionCurve::Seconds(float distance) const { // 0x64A970
	constexpr float metre = 316.05f; // retail has this beside 316.056, which is used elsewhere
	auto square = [](const Point& point) { return point.metres * metre * (point.metres * metre); };
	const float value = distance * distance;
	for (uint32_t i = 0; i < count; i++) {
		const float end = square(points[i]);
		if (value > end)
			continue;
		if (!i || end - value < 0.001f)
			return points[i].seconds;
		const float start = square(points[i - 1]);
		return points[i - 1].seconds + (points[i].seconds - points[i - 1].seconds) * ((value - start) / (end - start));
	}
	return count ? points[count - 1].seconds : 0.f;
}

float StepNoise::Radius(float now) const {
	if (!(now > 0.f) || !(speed > 0.f))
		return 0.f;
	const float at = std::min(now / speed, 1.f) * (points - 1);
	const uint32_t i = uint32_t(at), next = std::min(i + 1, points - 1);
	return (curve[i] + (float(curve[next]) - curve[i]) * (at - i)) / 255.f * radius;
}

const char *AiStateName(AiState state) {
	static const char *const names[] {"calm", "suspicious", "alert", "hostile", "looking for its target", "calm again"};
	return names[static_cast<uint8_t>(state)];
}

const SightShape& Awareness::Shape(const SightData& sight) const {
	switch (state) {
	case AiState::Hostile: return sight.hostile;
	case AiState::Alert: case AiState::LostTarget: return sight.searching;
	default: return sight.calm;
	}
}

bool Awareness::Wait(float seconds) {
	waited += seconds;
	if (looked && waited < interval)
		return false;
	looked = true;
	elapsed = waited;
	waited = 0.f;
	return true;
}

// 0x64CBF0. Two stages: something is there, then it is a threat. Both take longer the further away it is
void Awareness::Notice(float distance, const dtp::NpcSettings& settings) {
	if (!disturbed) {
		if (counter >= settings.disturbancePartly.Seconds(distance)) {
			disturbed = true;
			counter = 0.f;
		} else
			counter += elapsed;
		return;
	}
	counter += elapsed;
	if (counter >= settings.threatPartly.Seconds(distance)) {
		threat = true;
		counter = 0.f;
	}
}

// 0x638080, 0x637A60, 0x637BA0 and 0x637DE0, as far as what they ask exists here
AiState Awareness::Next() const {
	if (threat)
		return AiState::Hostile;
	switch (state) {
	case AiState::Hostile:
		return AiState::LostTarget;
	case AiState::LostTarget:
		return unseen >= calmDown ? AiState::CalmedDown : state;
	case AiState::Calm: case AiState::CalmedDown:
		return disturbed ? AiState::Suspicious : state;
	case AiState::Suspicious: // TODO: retail goes back to CalmedDown if they were alarmed before
		return disturbed ? state : AiState::Calm;
	default:
		return state;
	}
}

// In retail the disturbance goes through memories and goals. Here they only look there
bool Awareness::Heard(VectorArg from) {
	if (threat || state == AiState::Hostile) // knows more already
		return false;
	disturbed = knowsPlace = true;
	unseen = 0.f;
	lastSeen = from;
	if (state != AiState::Calm && state != AiState::CalmedDown)
		return false;
	state = AiState::Suspicious;
	return true;
}

bool Awareness::Attacked(VectorArg from) {
	disturbed = threat = knowsPlace = true;
	unseen = counter = 0.f;
	lastSeen = from;
	return std::exchange(state, AiState::Hostile) != AiState::Hostile;
}

bool Awareness::Look(bool sees, VectorArg target, float distance, const dtp::NpcSettings& settings) {
	if (sees) {
		unseen = 0.f;
		lastSeen = target;
		knowsPlace = true;
		if (!threat)
			Notice(distance, settings);
	} else {
		unseen += elapsed;
		counter = 0.f;
		if (unseen >= forgetTarget)
			threat = disturbed = false;
	}
	const AiState before = state;
	state = Next();
	if (state == AiState::Calm || state == AiState::CalmedDown)
		knowsPlace = false;
	return state != before;
}
