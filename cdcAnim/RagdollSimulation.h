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
// self-contact is opt-in, a pair of bodies touches in one point, and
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
	struct PairTouch { // of two bodies in the last step
		uint32_t other, key, firstRow;
		RagdollVector position, normal, force;
		std::array<RagdollVector, 2> tangents;
	};
	std::vector<PairTouch> pairTouches, nextPairTouches; // within this rig
	std::vector<PairTouch> otherTouches; // with rigs before this one
	std::vector<RagdollImpulseBody> bodies;
	std::vector<RagdollJoint> joints;
	RagdollStepState stepping;
	float linearDamping = 0.f, angularDamping = 0.f;
	float sleepLinear = 0.f, sleepAngular = 0.f, quiet = 0.f, steady = 0.f, age = 0.f;
	std::array<RagdollVector, maxBodies> restedAt {}; // where the bodies were when `steady` started
	uint32_t passes = 5;
	float lyingTime = 0.f;
	bool sleeps = true, asleep = false, placesBones = false;
	bool lying = false; // on ground that isn't steep
	bool jolted = false; // woken up since the last step, and wakes who it touches
	uint32_t id = 0; // never zero, and of this rig only
	SelfContacts selfContacts = SelfContacts::Disabled;

	// Of the current step
	struct Goal { float error, speed; };
	struct StepRows { std::vector<RagdollImpulseRow> rows; std::vector<Goal> goals; };
	struct Contact { uint32_t body, firstRow, numPoints; bool holds; RagdollVector normal; std::array<RagdollVector, 5> points; };
	struct Hit { uint32_t first, second, firstBody, secondBody; CollideContactPoint contact; }; // of two rigs
	struct PairContact {
		uint32_t other, key;
		const Part *firstPart, *secondPart;
		const RagdollImpulseBody *first, *second;
		int32_t firstIndex, secondIndex; // -1 if that one is asleep and doesn't move
		CollideContactPoint contact;
	};
	CollisionBodyGeometry around;
	std::vector<RagdollImpulseBody> previous;
	std::array<RagdollImpulseMass, maxBodies> masses;
	std::array<std::array<float, 8>, maxBodies> external {};
	StepRows own; // joints, then the ground, then contacts within the rig
	std::vector<Contact> made; // with the ground

	void Prepare(float time, const RagdollGround& ground);
	void Lie(float time, const RagdollVector& up, uint32_t numTouching);
	static void FindHits(float time, std::span<const StepEntry> entries, std::vector<Hit>& hits);
	static void SolveIsland(float time, std::span<const StepEntry> entries, std::span<const uint32_t> island, uint32_t which, std::span<const Hit> hits);
	static void AddPairRows(StepRows& to, const PairContact& pair, bool slides, std::span<const PairTouch> before, std::vector<PairTouch>& after);
	static void KeepPairForces(std::span<PairTouch> touches, std::span<const RagdollImpulseRow> rows);
	void Finish(float time, std::span<const RagdollImpulseRow> rows, std::span<const RagdollImpulseBody> solved);
	void Sleep();
	void Wake();
	static CollideContactPoint FindPairContact(const Part& first, const RagdollImpulseBody& a,
		const Part& second, const RagdollImpulseBody& b);
	void Integrate(uint32_t body, float time);
};

}
