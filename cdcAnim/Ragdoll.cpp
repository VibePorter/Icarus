#include "Ragdoll.h"
#include <algorithm>
#include <cmath>

namespace cdc {
namespace {
constexpr float step = 1.f / 120.f;
constexpr float gravity = 3100.f; // game units are approximately 316 per metre
constexpr float radius = 12.f;
constexpr uint32_t maxJoints = 512;

bool finite(VectorArg p) {
	return std::isfinite(p.x) && std::isfinite(p.y) && std::isfinite(p.z);
}
Vector point(const Matrix& m) { return {m.m[3][0], m.m[3][1], m.m[3][2], 0.f}; }
float length(VectorArg v) { return std::sqrt(v.x*v.x + v.y*v.y + v.z*v.z); }
Vector cross(VectorArg a, VectorArg b) {
	return {a.y*b.z-a.z*b.y, a.z*b.x-a.x*b.z, a.x*b.y-a.y*b.x, 0.f};
}
float dot(VectorArg a, VectorArg b) { return a.x*b.x+a.y*b.y+a.z*b.z; }
// Rotate a world-space vector from one bone direction to another, preserving twist.
Vector align(VectorArg value, VectorArg from, VectorArg to) {
	const float a = length(from), b = length(to);
	if (a < 0.001f || b < 0.001f) return value;
	const Vector u = from * (1.f/a), v = to * (1.f/b);
	const float c = std::clamp(dot(u,v), -1.f, 1.f);
	if (c > 0.9999f) return value;
	Vector axis = cross(u,v);
	float s = length(axis);
	if (s < 0.0001f) { // opposite directions: choose an axis at right angles
		axis = cross(u, std::fabs(u.z) < 0.9f ? Vector{0,0,1,0} : Vector{0,1,0,0});
		s = length(axis);
	}
	axis = axis * (1.f/s);
	return value*c + cross(axis,value)*s + axis*(dot(axis,value)*(1.f-c));
}
}

Ragdoll::Ragdoll(float x, float y) {
	const float n = std::hypot(x,y);
	directionX = n > 0.f ? x/n : 1.f;
	directionY = n > 0.f ? y/n : 0.f;
}

void Ragdoll::Update(float seconds) {
	if (std::isfinite(seconds) && seconds > 0.f)
		pending = std::min(pending + seconds, 0.1f);
}

void Ragdoll::Apply(Matrix *matrices, const uint32_t *parents, uint32_t count, VectorArg feet) {
	if (!matrices || !count || count > maxJoints || !finite(feet) || (NeedsParents() && !parents)) return;
	if (low) return;
	if (joints.empty()) {
		float highest = -INFINITY;
		for (uint32_t i=0; i<count; ++i) {
			const Vector p = point(matrices[i]);
			if (!finite(p) || (parents[i] != uint32_t(-1) && parents[i] >= i)) return;
			highest = std::max(highest,p.z);
		}
		low = highest - feet.z < 253.f;
		floorZ = feet.z;
		if (low) return;
		joints.reserve(count);
		for (uint32_t i=0; i<count; ++i) {
			const Vector p = point(matrices[i]);
			const int32_t parent = parents[i] == uint32_t(-1) ? -1 : int32_t(parents[i]);
			const float height = std::max(0.f,p.z-floorZ);
			const Vector push {directionX*height*0.003f, directionY*height*0.003f, 0.f, 0.f};
			joints.push_back({p,p+-push,p,parent,parent < 0 ? 0.f : length(p+-joints[parent].rest)});
		}
	}
	if (joints.size() != count) return;
	// Verlet integration with fixed steps and distance constraints. Both loops have fixed bounds.
	while (pending >= step) {
		for (Joint& j : joints) {
			const Vector velocity = (j.position+-j.previous)*0.985f;
			j.previous = j.position;
			j.position += velocity + Vector{0,0,-gravity*step*step,0};
			j.position.z = std::max(j.position.z, floorZ+radius);
		}
		for (int pass=0; pass<6; ++pass) {
			for (size_t i=1; i<joints.size(); ++i) {
				Joint& j = joints[i];
				if (j.parent < 0 || j.length < 0.001f) continue;
				Joint& p = joints[j.parent];
				const Vector delta = j.position+-p.position;
				const float d = length(delta);
				if (d < 0.001f) continue;
				const Vector correction = delta*((d-j.length)/(2.f*d));
				j.position += -correction;
				p.position += correction;
				j.position.z = std::max(j.position.z,floorZ+radius);
				p.position.z = std::max(p.position.z,floorZ+radius);
			}
		}
		pending -= step;
	}
	// Align each segment to its parent link. Leaves inherit the parent's turn.
	for (uint32_t i=0; i<count; ++i) {
		const Joint& j = joints[i];
		const int32_t link = j.parent >= 0 ? int32_t(i) : -1;
		const Vector from = link >= 0 ? j.rest+-joints[j.parent].rest : Vector{0,0,1,0};
		const Vector to = link >= 0 ? j.position+-joints[j.parent].position : from;
		for (int axis=0; axis<3; ++axis) {
			const Vector v {matrices[i].m[axis][0],matrices[i].m[axis][1],matrices[i].m[axis][2],0};
			const Vector r = align(v,from,to);
			matrices[i].m[axis][0]=r.x; matrices[i].m[axis][1]=r.y; matrices[i].m[axis][2]=r.z;
		}
		matrices[i].m[3][0]=j.position.x;
		matrices[i].m[3][1]=j.position.y;
		matrices[i].m[3][2]=j.position.z;
	}
}

bool Ragdoll::IsSettled() const {
	if (low) return true;
	if (joints.empty()) return false;
	for (const Joint& j : joints)
		if (length(j.position+-j.previous) > 0.2f) return false;
	return true;
}
}
