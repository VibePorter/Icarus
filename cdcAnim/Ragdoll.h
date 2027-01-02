#pragma once
#include <cstdio>
#include <cstdint>
#include <vector>
#include "cdcMath/Math.h"
#include "RagdollRig.h"
#include "RagdollPoseHistory.h"

namespace cdc {

// An independently simulated set of joints, initialized from the last animated pose.
// When the character has authored rig data, only its body bones are simulated;
// other model segments follow their nearest simulated ancestor.
// This is an Icarus approximation of the physics rig used by retail (AnimRagdollNode,
// 0x4736e0/0x473f90); mass and collision dimensions are decoded, but its
// joint limits, body rotations and world contacts are not simulated yet.
class Ragdoll {
	struct Joint {
		Vector position, previous, rest;
		int32_t parent = -1;
		float length = 0.f;
		uint32_t bone = 0;
		float inverseMass = 1.f;
		float contactRadius = 12.f;
	};
	std::vector<Joint> joints;
	RagdollPoseHistory initialAnimatedHistory;
	std::vector<RagdollBody> rigBodies;
	std::vector<int32_t> owners; // nearest simulated ancestor of each model segment
	float radiusScale = 1.f;
	uint32_t variantIndex = 0;
	uint64_t sample = 0;
	float elapsed = 0.f;
	bool authored = false;
	float directionX, directionY;
	float floorZ = 0.f, pending = 0.f;
	bool low = false;
public:
	Ragdoll(float x, float y, const RagdollVariant *rig = nullptr, uint32_t variant = 0);
	~Ragdoll();
	Ragdoll(const Ragdoll&) = delete;
	Ragdoll& operator=(const Ragdoll&) = delete;
	static uint32_t ActiveCount();
	void SetAnimatedHistory(const RagdollPoseHistory& history) { initialAnimatedHistory = history; }
	const RagdollPoseHistory& InitialAnimatedHistory() const { return initialAnimatedHistory; }
	void Update(float seconds);
	bool NeedsParents() const { return joints.empty() && !low; }
	// Parents are model segment indices, with -1 for the root. Needed on the first call only.
	// Matrices are world space.
	void Apply(Matrix *matrices, const uint32_t *parents, uint32_t count, VectorArg feet);
	// An opt-in CSV record of each body's center and its model bone transform.
	void WriteTrace(std::FILE *file, uint32_t instanceId, const Matrix *matrices, uint32_t count);
	bool IsSettled() const;
};
}
