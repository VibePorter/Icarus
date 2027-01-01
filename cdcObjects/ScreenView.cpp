#include <algorithm>
#include <cmath>
#include "ScreenView.h"

using cdc::Matrix;
using cdc::Vector;

namespace {

constexpr float unitsPerMeter = 316.05f; // 0xA9EBF0

float dot(const float *a, const float *b) { return a[0]*b[0] + a[1]*b[1] + a[2]*b[2]; }

bool normalize(float *v) {
	const float length = std::sqrt(dot(v, v));
	if (!(length > 1e-6f))
		return false;
	for (int i = 0; i < 3; i++)
		v[i] /= length;
	return true;
}

void cross(const float *a, const float *b, float *result) {
	result[0] = a[1]*b[2] - a[2]*b[1];
	result[1] = a[2]*b[0] - a[0]*b[2];
	result[2] = a[0]*b[1] - a[1]*b[0];
}

CinematicView makeView(const float *forward, const float *up, const float *position, float fov) {
	float axes[3][3]; // right, up, forward
	cross(forward, up, axes[0]);
	CinematicView view;
	if (!normalize(axes[0]))
		axes[0][0] = 1.f, axes[0][1] = axes[0][2] = 0.f;
	std::copy(forward, forward + 3, axes[2]);
	cross(axes[0], axes[2], axes[1]);
	view.matrix = cdc::identity4x4;
	for (int axis = 0; axis < 3; axis++) {
		for (int i = 0; i < 3; i++)
			view.matrix.m[i][axis] = axes[axis][i];
		view.matrix.m[3][axis] = -dot(axes[axis], position);
	}
	view.position = {position[0], position[1], position[2], 1.f};
	view.fov = fov;
	return view;
}

}

CinematicView SCREEN_LookFrom(const Matrix& bone, float fov) {
	float forward[] {-bone.m[1][0], -bone.m[1][1], -bone.m[1][2]};
	if (!normalize(forward))
		forward[0] = 0.f, forward[1] = -1.f, forward[2] = 0.f;
	return makeView(forward, bone.m[2], bone.m[3], fov);
}

CinematicView SCREEN_LookAt(const Matrix& bone, cdc::VectorArg place, float fov) {
	float forward[] {place.x - bone.m[3][0], place.y - bone.m[3][1], place.z - bone.m[3][2]};
	if (!normalize(forward))
		return SCREEN_LookFrom(bone, fov);
	const float up[] {0.f, 0.f, 1.f};
	return makeView(forward, up, bone.m[3], fov);
}

float SCREEN_Fov(const Matrix& from, const Matrix& to, float otherwise) {
	const float offset[] {to.m[3][0] - from.m[3][0], to.m[3][1] - from.m[3][1], to.m[3][2] - from.m[3][2]};
	const float degrees = dot(offset, from.m[0]) / unitsPerMeter * 100.f;
	return degrees >= 5.f ? std::min(degrees, 170.f) * 0.017453292f : otherwise; // retail has limits as well
}

float SCREEN_HorizontalFov(float vertical, float aspect) {
	return 2 * std::atan(std::tan(vertical / 2) * std::clamp(aspect, .01f, 16.f / 9.f));
}

Vector SCREEN_Ray(const CinematicView& view, float aspect, float x, float y) {
	const float up = std::tan(view.VerticalFov(aspect) / 2) * (1 - 2*y);
	const float right = std::tan(view.VerticalFov(aspect) / 2) * aspect * (2*x - 1);
	float ray[3];
	for (int i = 0; i < 3; i++)
		ray[i] = view.matrix.m[i][0] * right + view.matrix.m[i][1] * up + view.matrix.m[i][2];
	return {ray[0], ray[1], ray[2], 0.f};
}

bool SCREEN_Hit(const std::vector<cdc::MeshTriangle>& triangles, const Matrix& matrix,
	cdc::VectorArg origin, cdc::VectorArg direction, float uv[2]) {
	const float from[] {origin.x, origin.y, origin.z}, ray[] {direction.x, direction.y, direction.z};
	float nearest = INFINITY;
	for (auto& triangle : triangles) {
		float corners[3][3];
		for (int c = 0; c < 3; c++) {
			const auto& p = triangle.position[c];
			for (int i = 0; i < 3; i++)
				corners[c][i] = matrix.m[0][i]*p.x + matrix.m[1][i]*p.y + matrix.m[2][i]*p.z + matrix.m[3][i];
		}
		float a[3], b[3], start[3], p[3], q[3];
		for (int i = 0; i < 3; i++) {
			a[i] = corners[1][i] - corners[0][i];
			b[i] = corners[2][i] - corners[0][i];
			start[i] = from[i] - corners[0][i];
		}
		cross(ray, b, p);
		const float det = dot(a, p);
		if (!(std::fabs(det) > 1e-9f))
			continue;
		const float s = dot(start, p) / det;
		cross(start, a, q);
		const float t = dot(ray, q) / det, distance = dot(b, q) / det;
		if (!(s >= 0.f && t >= 0.f && s + t <= 1.f && distance > 0.f && distance < nearest))
			continue;
		nearest = distance;
		for (int i = 0; i < 2; i++)
			uv[i] = triangle.uv[0][i] * (1 - s - t) + triangle.uv[1][i] * s + triangle.uv[2][i] * t;
	}
	return nearest < INFINITY;
}

void ScreenCamera::Update(const CinematicView *wanted, float elapsed) {
	if (wanted)
		target = *wanted;
	const float step = std::max(elapsed, 0.f) / seconds;
	part = std::clamp(part + (wanted ? step : -step), 0.f, 1.f);
}

CinematicView ScreenCamera::View(const CinematicView& own) const {
	if (part <= 0.f)
		return own;
	const float t = part * part * (3 - 2*part);
	auto mix = [t](float a, float b) { return a + (b - a) * t; };
	float forward[3], up[3], position[3];
	for (int i = 0; i < 3; i++) {
		forward[i] = mix(own.matrix.m[i][2], target.matrix.m[i][2]);
		up[i] = mix(own.matrix.m[i][1], target.matrix.m[i][1]);
	}
	position[0] = mix(own.position.x, target.position.x);
	position[1] = mix(own.position.y, target.position.y);
	position[2] = mix(own.position.z, target.position.z);
	float side[3];
	const bool turns = normalize(forward);
	cross(forward, up, side);
	if (part >= 1.f || !turns || !normalize(side)) // the other way round, there is nothing in between
		return target;
	return makeView(forward, up, position, mix(own.fov, target.fov));
}
