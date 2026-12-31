#include <algorithm>
#include <cmath>
#include "BodyFall.h"

namespace cdc {

BodyFall::BodyFall(float dx, float dy) {
	const float length = std::hypot(dx, dy);
	x = length > 0.f ? dx / length : 1.f;
	y = length > 0.f ? dy / length : 0.f;
}

void BodyFall::Update(float seconds) {
	// A thin rod of 1.8 m that stands on the floor: 3 g / (2 length)
	constexpr float pull = 8.2f, step = 1 / 120.f;
	for (float left = std::min(seconds, 1.f); left > 0.f && angle < flat; left -= step) {
		const float dt = std::min(left, step);
		rate += pull * std::sin(angle) * dt;
		angle = std::min(angle + (rate + 0.5f) * dt, flat); // half a radian per second is the push
	}
}

void BodyFall::Apply(Matrix *matrices, uint32_t count, VectorArg feet) {
	if (!judged && count) {
		judged = true;
		float highest = -INFINITY;
		for (uint32_t i = 0; i < count; i++)
			highest = std::max(highest, matrices[i].m[3][2]);
		low = highest - feet.z < lowHeight;
	}
	if (low)
		return;
	const float s = std::sin(angle), c = std::cos(angle), t = 1.f - c;
	const float ax = -y, ay = x; // up turns towards the direction around this
	const float r[3][3] { // rows
		{t * ax * ax + c, t * ax * ay, s * ay},
		{t * ax * ay, t * ay * ay + c, -s * ax},
		{-s * ay, s * ax, c}
	};
	float lowest = INFINITY;
	for (uint32_t i = 0; i < count; i++) {
		for (int k = 0; k < 4; k++) {
			float *v = matrices[i].m[k];
			const float from[3] {v[0] - (k == 3 ? feet.x : 0.f), v[1] - (k == 3 ? feet.y : 0.f), v[2] - (k == 3 ? feet.z : 0.f)};
			for (int j = 0; j < 3; j++)
				v[j] = r[j][0] * from[0] + r[j][1] * from[1] + r[j][2] * from[2] + (k == 3 ? feet.vec128[j] : 0.f);
		}
		lowest = std::min(lowest, matrices[i].m[3][2]);
	}
	const float lift = feet.z + thickness * s - lowest;
	if (count && lift > 0.f)
		for (uint32_t i = 0; i < count; i++)
			matrices[i].m[3][2] += lift;
}

}
