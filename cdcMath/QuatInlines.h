#pragma once
#include <cmath>
#include "Math.h"

namespace cdc {

inline Quat operator*(QuatArg quatA, QuatArg quatB) { // line 63
	return {
		quatA.w*quatB.x + quatA.x*quatB.w + quatA.y*quatB.z - quatA.z*quatB.y, // i
		quatA.w*quatB.y - quatA.x*quatB.z + quatA.y*quatB.w + quatA.z*quatB.x, // j
		quatA.w*quatB.z + quatA.x*quatB.y - quatA.y*quatB.x + quatA.z*quatB.w, // k
		quatA.w*quatB.w - quatA.x*quatB.x - quatA.y*quatB.y - quatA.z*quatB.z  // 1
	};
}

inline void Slerp(const float *a, const float *b, float t, float *q) { // 0x4CF750
	float dot = a[0]*b[0] + a[1]*b[1] + a[2]*b[2] + a[3]*b[3];
	const float sign = dot < 0 ? -1.f : 1.f; // the short way
	dot *= sign;
	float from = 1 - t, to = t;
	if (dot < 0.9999f) {
		const float angle = std::acos(dot), sine = std::sin(angle);
		from = std::sin(from * angle) / sine;
		to = std::sin(to * angle) / sine;
	}
	float length = 0;
	for (int i = 0; i < 4; i++) {
		q[i] = a[i] * from + b[i] * sign * to;
		length += q[i] * q[i];
	}
	length = std::sqrt(length);
	for (int i = 0; i < 4; i++)
		q[i] /= length;
}

}
