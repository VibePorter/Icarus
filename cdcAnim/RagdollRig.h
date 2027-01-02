#pragma once
#include <array>
#include <cstdint>
#include <vector>
#include "cdcMath/Math.h"

namespace cdc {

// The authored bodies of one ragdoll variant. Retail creates bodies from these
// records in 0x511910/0x5112A0 and passes their shapes and joints to 0x5107B0.
struct RagdollBody {
	uint16_t bone = 0;
	uint16_t startBone = 0, endBone = 0;
	int32_t parent = -1; // index of a body, not of a model segment
	Vector startOffset {}, endOffset {};
	float mass = 0.f; // raw +0x28; retail multiplies by variant +4 and 0.01
	float radius = 0.f; // +0x2C, radius for a capsule or half width for a box
	float secondRadius = 0.f; // +0x34, second box half width
	uint8_t box = 0; // +0x30: 0 is capsule, nonzero is box
	float bodyParameter38 = 0.f; // +0x38, passed to physics body setup
	// +0x3C -> shape +0x74, friction: times the weight of the body it is the most that the ground holds
	float bodyParameter3C = 0.f;
	uint32_t joint = 0; // +0x40: 0 root, 1 hinge, 2 two axes, 3 cone, 4 free
	Vector jointOffset {}; // +0x44, added to the start point to locate the joint
	Vector jointAxisA {}, jointAxisB {}; // +0x50, +0x5C, normalized for joint creation
	std::array<float,5> angles {}; // +0x68..+0x78, degrees, converted to radians by retail
	float jointAxisParameter = 0.f; // +0x7C, clamped then passed to each constrained axis
	uint32_t flags80 = 0; // +0x80, present in the record but not read by 0x5112A0
};
struct RagdollVariant {
	std::vector<RagdollBody> bodies;
	float massScale = 1.f; // +4
	float radiusScale = 1.f; // +0xC
	float inertiaScale = 1.f; // +0x2C -> component +0x1394; independent of body mass
	float angularDamping = 0.f; // +0x20 -> body +0x158
	float linearDamping = 0.f; // +0x24 -> body +0x154
	float frictionScale = 0.f; // +0x40, if it is above zero. +8 is a number that bodies have in common
	bool sleeps = true; // +0x10 -> body +0x10C
	float sleepAngularSpeed = 0.f, sleepLinearSpeed = 0.f; // +0x14, +0x18 -> body +0x104, +0x100
	uint8_t passes = 5; // +0x28 -> joint +0x17B. At least 5 and at most 10 are made
	bool bodiesPlaceBones = false; // +0x30: else only the first body does, and the skeleton the rest
	float jointForceScale = 0.f; // +0x3C, if it is above zero
	float angularSoftness = 0.f, linearSoftness = 0.f; // +0x44, +0x48, of joint rows
	float warmStart = 0.f; // +0x4C: what joints keep of their last impulses, 0 to 1
};
struct RagdollRig {
	std::vector<RagdollVariant> variants;
	// 0x76B500 reads nine words at tune data +0x3A4. Only the low byte
	// selects a variant; words 6 and 8 also use -1 as an absent choice.
	// Actor state and the number of active ragdolls determine which one is used.
	std::array<uint32_t,9> choices {};
	// The ordinary death path uses choice 4; a knocked-out person uses choice 2.
	// The graph also has scene-specific branches not represented here.
	const RagdollVariant *DefaultVariant(bool knockedOut, uint32_t activeBodies = 1) const {
		if (variants.empty()) return nullptr;
		uint32_t wanted = choices[knockedOut ? 2 : 4];
		if (!knockedOut && activeBodies >= choices[5] && choices[6] != uint32_t(-1))
			wanted = activeBodies >= choices[7] && choices[8] != uint32_t(-1) ? choices[8] : choices[6];
		wanted &= 0xFF;
		return &variants[wanted < variants.size() ? wanted : variants.size() - 1];
	}
};

}
