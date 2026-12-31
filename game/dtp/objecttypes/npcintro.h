#pragma once
#include <cstddef>
#include <cstdint>

namespace dtp {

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
	float min, max; // probably seconds until another one is chosen
	uint32_t unknown10[4];
};

struct NpcOccupations {
	uint32_t unknown0[2];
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

struct IntroDataNpc {
	static constexpr uint32_t kType = 0x409;

	uint32_t type; // 0
	uint32_t unknown4[14];
	const NpcVoice *voice; // 3C, replaces the other one if there is one
	uint32_t unknown40[2];
	uint16_t ownVoice; // 48, 0xFFFF for none
	uint16_t unknown4A;
	uint32_t unknown4C;
	const NpcBehaviour *behaviours; // 50
	uint32_t numBehaviours; // 54
	uint32_t unknown58;
	uint32_t flags; // 5C, 1 invulnerable, 2 immortal, 4 the health is used
	float health; // 60
};

static_assert(sizeof(NpcOccupation) == 0x20 && (sizeof(void*) != 4 || (sizeof(NpcOccupations) == 0x10 && sizeof(NpcAtAnchor) == 0x18 && sizeof(NpcBehaviour) == 0x10)));
static_assert(sizeof(void*) != 4 || (offsetof(IntroDataNpc, voice) == 0x3C && offsetof(IntroDataNpc, behaviours) == 0x50 && offsetof(IntroDataNpc, flags) == 0x5C && sizeof(IntroDataNpc) == 0x64));

}
