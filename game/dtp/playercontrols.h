#pragma once
#include <cstdint>

namespace dtp {

// The layouts are the serialized ones on x86 only. Elsewhere cdcResource/DTPTypes.cpp fills them.

// Which logic inputs work. In inputmap_database.drm
struct InputMap {
	const char *name; // 0
	uint32_t numInputs; // 4
	uint32_t *inputs; // 8, ids of LogicInputBlobs
};

// Which movies the HUD has in each group. The player's start data names one of these tables
struct HudMovie {
	uint32_t type; // 0
	uint32_t dword4;
	uint32_t *index; // 8, in the list of GlobalScaleformDatabase if type is 0. Otherwise a movie of its own, null in native builds
};

struct HudEntry {
	HudMovie *movie; // 0
	uint32_t delay; // 4, milliseconds until it appears
};

struct HudGroup {
	uint32_t id; // 0
	uint32_t flags; // 4
	HudEntry *entries; // 8
	uint32_t numEntries; // C
};

struct HudGroups {
	HudGroup *groups; // 0
	uint32_t numGroups; // 4
};

static_assert(sizeof(void*) != 4 || (sizeof(InputMap) == 0xC && sizeof(HudMovie) == 0xC && sizeof(HudEntry) == 8 && sizeof(HudGroup) == 0x10));

}
