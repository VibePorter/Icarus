#pragma once
#include <cstddef>
#include <cstdint>

namespace dtp {

struct AnimEntry;
struct NpcSettings;

// The animations of an object beside its own, at +0xC4 of its base data. People have all of
// theirs there, in libraries that their objects share. 0x5A5CA0
struct AnimLibrary {
	const AnimEntry *animations;
	uint16_t count;
};

static_assert(sizeof(void*) != 4 || sizeof(AnimLibrary) == 8);

// The data that objects of NPCs have for their instances (tune data). Only what choosing the
// animation for standing needs is known.

// Which hosted graph the Hosted nodes with a slot number run. 0x6593D8
struct HostedSlot {
	uint32_t slot;
	uint32_t graph;
};

struct MovementCriterion {
	uint8_t any; // every value fits
	uint32_t count;
	const uint32_t *values;
};

struct MovementAnim {
	uint32_t list; // 1 for the library, else the animations of the object
	const uint16_t *animation; // the number in that list
};

// One of several loops for walking
struct MovementLoop {
	uint32_t unknown0; // 1 in all that were seen
	MovementAnim anim;
	float weight; // how often it is chosen
};

struct MovementSet {
	// How the set moves somebody. 0x740250
	enum LoopKind : uint32_t {
		NoLoops,
		Directions, // `loops` is six MovementAnim, the first one for straight on
		Weighted, // `numLoops` of MovementLoop
	};

	uint8_t unknown0[0x40];
	// Of a kind that is not known, of another one, and of the AI state
	MovementCriterion criteria[3]; // 40
	uint8_t enabled; // 64
	uint8_t unknown65[3];
	uint32_t loopKind; // 68
	uint32_t numLoops; // 6C
	const void *loops; // 70
	uint8_t unknown74[0x18];
	MovementAnim start; // 8C, the pose that standing begins with, one frame
	uint8_t unknown94[8];
	MovementAnim idle; // 9C, what is played while standing
	uint8_t unknownA4[0x1C];
};

struct NpcMovement {
	uint8_t unknown0[0x480];
	uint32_t numSlots; // 480
	const HostedSlot *slots; // 484
	uint8_t unknown488[0xB4];
	uint32_t numSets; // 53C
	const MovementSet *sets; // 540
#ifdef ICARUS_NATIVE_RESOURCES
	uint32_t settings; // id of the dtp::NpcSettings, 0 without
#else
	uint8_t unknown544[0x1AC];
	const NpcSettings *settings; // 6F0, null if they are not loaded
#endif
};

static_assert(sizeof(void*) != 4 || (sizeof(MovementSet) == 0xC0 && offsetof(MovementSet, loops) == 0x70 && offsetof(MovementSet, start) == 0x8C && offsetof(MovementSet, idle) == 0x9C));
static_assert(sizeof(void*) != 4 || (offsetof(NpcMovement, slots) == 0x484 && offsetof(NpcMovement, sets) == 0x540));
#ifndef ICARUS_NATIVE_RESOURCES
static_assert(offsetof(NpcMovement, settings) == 0x6F0);
#endif

}
