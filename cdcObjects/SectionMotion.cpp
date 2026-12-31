#include <algorithm>
#include <cmath>
#include "SectionMotion.h"

MotionPath MotionPath::Make(const dtp::UberObjectProp::SectionProp& section, uint32_t index, uint32_t motion,
	const dtp::IntroDataUberObject *extra)
{
	auto& m = section.motions[motion];
	MotionPath path {m.from, m.to, m.speed, m.acceleration, m.acceleration}; // TODO: another deceleration, +0xEC in the data of the level
	if (extra && extra->HasLinks())
		for (uint32_t i = 0; i < extra->numMotions; i++) {
			auto& change = extra->motions[i];
			if (change.section != index || change.motion != motion)
				continue;
			path.from = change.from;
			path.to = change.to;
			if (change.hasSpeed)
				path.speed = change.speed;
			if (change.hasAcceleration)
				path.acceleration = path.deceleration = change.acceleration;
			break;
		}
	return path;
}

void SectionMotion::Set(uint32_t to) { // 0x707500
	if (to > ToStart)
		return;
	mode = to;
	travelled = velocity = 0.f;
}

bool SectionMotion::Update(const MotionPath& path, float seconds) {
	if (!IsMoving() || !(seconds > 0.f))
		return false;
	const float distance = std::fabs(path.to - path.from);
	const float remaining = distance - travelled;
	if (path.acceleration > 0.f && path.deceleration > 0.f) // slow enough to stop in time
		velocity = std::min({velocity + path.acceleration * seconds, path.speed, std::sqrt(2.f * path.deceleration * std::max(remaining, 0.f))});
	else
		velocity = path.speed;
	const float step = velocity * seconds;
	// Without a speed, or when what is left is too short to count, it would never arrive
	if (step > 0.f && step < remaining && travelled + step > travelled) {
		travelled += step;
		return false;
	}
	Set(mode == ToEnd ? AtEnd : AtStart);
	return true;
}

float SectionMotion::Offset(const MotionPath& path) const {
	const float way = path.to < path.from ? -travelled : travelled;
	switch (mode) {
	case AtEnd: return path.to;
	case ToEnd: return path.from + way;
	case ToStart: return path.to - way;
	}
	return path.from;
}
