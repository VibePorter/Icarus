#pragma once
#include <cstddef>
#include <cstdint>

namespace dtp {

// What animation graphs need beside the graph itself. Names are guessed.

// One of the animations of a random set, 0x46E6C0
struct AnimRandomEntry {
	uint16_t list; // 1 for the library, else the animations of the object
	const uint16_t *animation; // the number in that list
	float weight;
};

// At +0xD8 of the base data of an object, their number is at +0xD4
struct AnimRandomSet {
	uint32_t count;
	const AnimRandomEntry *entries;
};

// How long an object of family 0x5A stays in a state before it leaves by a transition whose
// condition is of type 0xC. 0x6E83D0, 0x6E86E0
struct AnimDelay {
	int32_t transition; // the id of it
	uint8_t enabled;
	float min, max; // seconds
	uint32_t numSounds; // that the transition plays, not used here
	uint32_t sounds; // serialized
};

struct AnimDelays { // at +8 of the tune data
	uint32_t count;
	const AnimDelay *entries;
};

// The animation that the dynamic fragments of an object of family 0x55 get. 0x6CF040
struct AnimIdle { // at +0x68 of the tune data
	uint16_t list; // 1 for the library
	const uint16_t *animation;
};

static_assert(sizeof(AnimDelay) == 0x18 && offsetof(AnimDelay, max) == 0xC);
static_assert(sizeof(void*) != 4 || (sizeof(AnimRandomEntry) == 12 && sizeof(AnimRandomSet) == 8));
static_assert(sizeof(void*) != 4 || (sizeof(AnimDelays) == 8 && sizeof(AnimIdle) == 8));

}
