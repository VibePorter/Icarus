#pragma once
#include <cstdio>
#include <cstdint>
#include <vector>
#include "cdcMath/Math.h"
#include "RagdollRig.h"
#include "RagdollPoseHistory.h"
#include "RagdollSimulation.h"

namespace cdc {

// The fall of a character, from its last animated pose on. With a complete rig in its data, rigid bodies
// move the bones that have one (AnimRagdollNode, 0x4736E0, 0x473F90) and the rest keep their last pose.
// Without one there is only a rough fall of points onto a flat floor, which is not from retail.
class Ragdoll {
	struct Joint {
		Vector position, previous, rest;
		int32_t parent = -1;
		float length = 0.f;
		uint32_t bone = 0;
		float inverseMass = 1.f;
		float contactRadius = 12.f;
	};
	struct Bone { // against its parent, as in the last animated pose
		int32_t parent = -1, body = -1;
		RagdollVector offset {};
		std::array<float,4> rotation {0.f,0.f,0.f,1.f};
	};
	std::unique_ptr<RagdollSimulation> simulation;
	std::vector<Bone> bones;
	RagdollGround ground;
	RagdollVariant variant;
	std::vector<Joint> joints;
	RagdollPoseHistory initialAnimatedHistory;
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
	// The world queues rigid rigs for a shared step. First-frame and fallback
	// falls continue through Update until a rigid rig has been initialized.
	bool QueueRigidStep(float seconds, std::vector<RagdollSimulation::StepEntry>& entries);
	void SetGround(RagdollGround solid) { ground = std::move(solid); } // else a flat floor at the feet
	bool NeedsParents() const { return !simulation && joints.empty() && !low; }
	// Parents are model segment indices, with -1 for the root, and pivots are where segments are against them
	// in the model as it was built. Both are needed on the first call only, and without pivots the pose
	// has to be like the model. Matrices are world space.
	void Apply(Matrix *matrices, const uint32_t *parents, uint32_t count, VectorArg feet, const RagdollVector *pivots = nullptr);
	// An opt-in CSV record of each body's center and its model bone transform.
	void WriteTrace(std::FILE *file, uint32_t instanceId, const Matrix *matrices, uint32_t count);
	bool IsSettled() const;
	const RagdollSimulation *GetSimulation() const { return simulation.get(); }
private:
	bool Simulate(const Matrix *matrices, const uint32_t *parents, uint32_t count, const RagdollVector *pivots);
	void WriteBones(Matrix *matrices) const;
};
}
