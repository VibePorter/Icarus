#pragma once
#include <cstdint>
#include "cdcMath/Math.h"

namespace cdc {

// Someone who falls over: the pose they have tips over at the feet like a plank, until it lies on the
// floor. This is our own. Retail hands the body to a ragdoll (DX3RagdollData), which does not exist.
class BodyFall {
	float x, y; // direction
	float angle = 0.05f, rate = 0.f;
	bool judged = false, low = false; // someone who is on the floor already only stops moving
public:
	static constexpr float flat = 1.57079633f;
	static constexpr float thickness = 35.f; // of the body around its bones, about 11 cm

	static constexpr float lowHeight = 253.f; // 0.8 m

	BodyFall(float x, float y);
	void Update(float seconds);
	bool IsOver() const { return low || angle >= flat; }
	float Angle() const { return angle; }
	// Matrices of bones in the world. No bone ends up under the floor at `feet`
	void Apply(Matrix *matrices, uint32_t count, VectorArg feet);
};

}
