#pragma once
#include <cstddef>
#include <cstdint>

namespace dtp {

struct NpcSettings;
struct WaypointSet;

// What a level says about a person. Little of it is known. Serialized on
// x86, else cdcWorld/IntroExtraDataConvert.cpp fills it.
struct NpcVoice {
	uint32_t kind; // only 0 has a number
	uint16_t number;
};

// Something to do while nothing happens
struct NpcOccupation {
	uint32_t graph; // id, see cdcResource/OccupationData.h
	uint32_t weight;
	float min, max; // seconds until it is over, 0x652520
	uint32_t unknown10[10];
};

struct NpcOccupations {
	uint32_t percent; // how likely at a node of a route
	uint32_t stays; // for good, only the low byte
	uint32_t count; // 8
	const NpcOccupation *entries; // C
};

// At a chair, a railing or another place that is an uber object of its own
struct NpcAtAnchor {
	uint32_t anchor; // intro id
	uint32_t section;
	NpcOccupations list; // 8
};

struct NpcBehaviour {
	enum Kind : uint32_t { Here = 0, AtAnchor = 1 };
	uint32_t kind;
	union { // by kind. Null for other kinds, except on x86
		const NpcOccupations *here;
		const NpcAtAnchor *atAnchor;
	};
	uint32_t unknown8[2];
};

// The way a person walks by itself, 0x792240
struct NpcRoute {
	const WaypointSet *set;
	int32_t node; // where it starts, or -1 for the nearest one
};

struct NpcItem {
	uint32_t pickup;
	uint32_t unknown4[2];
	uint32_t count; // C
	uint32_t unknown10[7];
};

struct IntroDataNpc {
	static constexpr uint32_t kType = 0x409;

	uint32_t type; // 0
	uint32_t unknown4[5];
	uint32_t faction; // 18, a number in the table of the global database
	uint32_t unknown1C[7];
	// Replaces the one of the object. Null or 0 without
#ifdef ICARUS_NATIVE_RESOURCES
	uint32_t settings; // 38, id of the dtp::NpcSettings
#else
	const NpcSettings *settings; // 38
#endif
	const NpcVoice *voice; // 3C, replaces the other one if there is one
	uint32_t unknown40[2];
	uint16_t ownVoice; // 48, 0xFFFF for none
	uint16_t unknown4A;
	uint32_t unknown4C;
	uint32_t unknown50; // mostly the same pointer as 58
	enum Start : uint32_t { Walks = 0, Occupied = 1 };
	uint32_t start; // 54
	union { // 58, by that. Null for other kinds, except on x86
		const NpcRoute *route;
		const NpcBehaviour *behaviour;
	};
	uint32_t flags; // 5C, 1 invulnerable, 2 immortal, 4 the health is used
	float health; // 60
	int32_t weapon; // 64, one of the items, or -1. 0x66F8F0
	int32_t grenade; // 68, the same
	uint32_t unknown6C;
	uint32_t numItems; // 70
	const NpcItem *items; // 74
};

static_assert(sizeof(NpcItem) == 0x2C);
static_assert(sizeof(NpcOccupation) == 0x38 && (sizeof(void*) != 4 || (sizeof(NpcOccupations) == 0x10 && sizeof(NpcAtAnchor) == 0x18 && sizeof(NpcBehaviour) == 0x10)));
static_assert(sizeof(void*) != 4 || (offsetof(IntroDataNpc, faction) == 0x18 && offsetof(IntroDataNpc, voice) == 0x3C && offsetof(IntroDataNpc, behaviour) == 0x58 && offsetof(IntroDataNpc, flags) == 0x5C && offsetof(IntroDataNpc, weapon) == 0x64 && sizeof(IntroDataNpc) == 0x78));

}
