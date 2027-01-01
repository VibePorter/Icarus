#pragma once
#include <cstdint>
#include <vector>
#include "cdcMath/Math.h"

namespace cdc {

// An independently simulated set of joints, initialized from the last animated pose.
// This is an Icarus approximation of the physics rig used by retail (AnimRagdollNode,
// 0x4736e0/0x473f90); its mass, joint limits and collision shapes are not decoded yet.
class Ragdoll {
	struct Joint {
		Vector position, previous, rest;
		int32_t parent = -1;
		float length = 0.f;
	};
	std::vector<Joint> joints;
	float directionX, directionY;
	float floorZ = 0.f, pending = 0.f;
	bool low = false;
public:
	Ragdoll(float x, float y);
	void Update(float seconds);
	bool NeedsParents() const { return joints.empty() && !low; }
	// Parents are model segment indices, with -1 for the root. Needed on the first call only.
	// Matrices are world space.
	void Apply(Matrix *matrices, const uint32_t *parents, uint32_t count, VectorArg feet);
	bool IsSettled() const;
};
}
