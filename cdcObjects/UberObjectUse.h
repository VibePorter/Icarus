#pragma once
#include <cmath>
#include <cstdint>
#include "cdcMath/Math.h"

// Geometry for using sections of uber objects, without engine dependencies
namespace cdc {

// Whether the ray enters the box, which is in the space of the matrix. The direction has a length
// of one. The distance is zero if the ray starts inside.
inline bool RayHitsBox(VectorArg origin, VectorArg direction, MatrixArg matrix, VectorArg min, VectorArg max, float& distance) {
	float enter = 0.f, leave = INFINITY;
	const float from[] = {origin.x - matrix.m[3][0], origin.y - matrix.m[3][1], origin.z - matrix.m[3][2]};
	for (int i = 0; i < 3; i++) {
		const float *axis = matrix.m[i]; // these are at right angles but can be scaled
		const float square = axis[0]*axis[0] + axis[1]*axis[1] + axis[2]*axis[2];
		if (!(square > 0.f) || !(min.vec128[i] <= max.vec128[i]))
			return false;
		const float start = (from[0]*axis[0] + from[1]*axis[1] + from[2]*axis[2]) / square;
		const float step = (direction.x*axis[0] + direction.y*axis[1] + direction.z*axis[2]) / square;
		if (std::fabs(step) < 1e-9f) {
			if (start < min.vec128[i] || start > max.vec128[i])
				return false;
			continue;
		}
		const float a = (min.vec128[i] - start) / step, b = (max.vec128[i] - start) / step;
		enter = std::fmax(enter, std::fmin(a, b));
		leave = std::fmin(leave, std::fmax(a, b));
	}
	distance = enter;
	return enter <= leave;
}

// Whether someone who looks into this direction faces that side of an object. 0x689170
inline bool FacesSide(VectorArg direction, MatrixArg matrix, uint32_t side) {
	const float *axis = matrix.m[side <= 5 ? side % 3 : 0];
	const float dot = direction.x*axis[0] + direction.y*axis[1] + direction.z*axis[2];
	return (side >= 3 && side <= 5 ? -dot : dot) < -0.2f;
}

}
