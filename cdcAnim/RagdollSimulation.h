#pragma once
#include <array>
#include <cstdint>
#include <functional>
#include <memory>
#include <span>
#include <vector>
#include "RagdollJoint.h"
#include "RagdollRig.h"
#include "RagdollStep.h"
#include "cdcWorld/CollisionWorld.h"

namespace cdc {

// What is solid within a box of the world
using RagdollGround = std::function<void(VectorArg min, VectorArg max, CollisionBodyGeometry& out)>;

// A ragdoll like those of retail: rigid bodies with the sizes, masses and joints of the character's data.
// Each step solves joints and contacts together by impulses (RagdollComponent 0x511910, step 0x511BE0).
// The unit of time is a thirtieth of a second in here, as in the data.
//
// Not like retail: boxes are rounded off and touch the ground with up to four capsules (retail: 0x492880),
// self-contact is opt-in, cross-rig contacts are solved after each rig's terrain and joint rows, and
// things that move do not carry them. How long the joints take to get as tight as they should is a guess.
class RagdollSimulation {
public:
	struct Pose { // of a bone, in the world
		RagdollVector position;
		std::array<float, 4> rotation;
	};
	static constexpr uint32_t maxBodies = 24; // 0x511910
	enum class SelfContacts { Disabled, Normal, Friction };
	static constexpr float gravity = 3.44f; // 0x4C7E00

	// Bones of the model as it was built, relative to its origin, and as they are now. What they were
	// `seconds` before gives the bodies their first speed, and may be empty. Null if the data makes no sense.
	static std::unique_ptr<RagdollSimulation> Make(const RagdollVariant& rig, std::span<const RagdollVector> built,
		std::span<const Pose> now, std::span<const Pose> before, float seconds, SelfContacts contacts = SelfContacts::Disabled);

	void Step(float seconds, const RagdollGround& ground);
	struct StepEntry {
		RagdollSimulation *simulation;
		const RagdollGround *ground;
	};
	// Step all rigid rigs from the same clock, including sleepers they may hit.
	static void StepTogether(float seconds, RagdollStepState& clock, std::span<const StepEntry> entries);
	void Push(uint32_t body, const RagdollVector& speed); // wakes it up
	bool IsAsleep() const { return asleep; }

	uint32_t NumBodies() const { return uint32_t(bodies.size()); }
	const RagdollImpulseBody& GetBody(uint32_t body) const { return bodies[body]; }
	uint32_t GetBone(uint32_t body) const { return parts[body].bone; }
	bool PlacesBone(uint32_t body) const { return !body || placesBones; } // else it only turns it
	RagdollVector GetBonePosition(uint32_t body) const;
	std::span<const RagdollJoint> GetJoints() const { return joints; }

private:
	struct Capsule { RagdollVector start, end; float radius; }; // relative to the body
	struct Part {
		uint32_t bone = 0;
		uint32_t excludedPairs = 0; // lower-index parts that may overlap this one at rest
		RagdollVector centerOffset {}; // from the bone
		std::vector<Capsule> capsules;
		float mass = 0.f, friction = 0.f;
		float thinnest = 0.f, reach = 0.f; // the smallest and largest distance from the center to the outside
		std::array<float, 9> inverseInertia {};
	};
	struct Touch { RagdollVector position, force; bool used; };
	std::vector<Part> parts;
	std::vector<std::vector<Touch>> touches; // of each body in the last step
	struct PairTouch {
		uint32_t key, firstRow;
		RagdollVector position, normal, force;
		std::array<RagdollVector, 2> tangents;
	};
	std::vector<PairTouch> pairTouches, nextPairTouches;
	std::vector<RagdollImpulseBody> bodies;
	std::array<RagdollVector, maxBodies> supportNormals {}; // upward terrain contact in the last step
	std::vector<RagdollJoint> joints;
	RagdollStepState stepping;
	float linearDamping = 0.f, angularDamping = 0.f;
	float sleepLinear = 0.f, sleepAngular = 0.f, quiet = 0.f, age = 0.f;
	uint32_t passes = 5;
	bool sleeps = true, asleep = false, placesBones = false;
	SelfContacts selfContacts = SelfContacts::Disabled;

	CollisionBodyGeometry around; // of the current step
	void Advance(float time, const RagdollGround& ground);
	void FinishStep(float time);
	void Wake() { asleep = false; quiet = 0.f; }
	static CollideContactPoint FindPairContact(const Part& first, const RagdollImpulseBody& a,
		const Part& second, const RagdollImpulseBody& b);
	void ResolveContacts(RagdollSimulation& other, float time);
	void Integrate(uint32_t body, float time);
};

}
