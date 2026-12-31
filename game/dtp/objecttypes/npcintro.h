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

struct IntroDataNpc {
	static constexpr uint32_t kType = 0x409;

	uint32_t type; // 0
	uint32_t unknown4[14];
	const NpcVoice *voice; // 3C, replaces the other one if there is one
	uint32_t unknown40[2];
	uint16_t ownVoice; // 48, 0xFFFF for none
	uint16_t unknown4A;
	uint32_t unknown4C[4];
	uint32_t flags; // 5C, 1 invulnerable, 2 immortal, 4 the health is used
	float health; // 60
};

static_assert(sizeof(void*) != 4 || (offsetof(IntroDataNpc, voice) == 0x3C && offsetof(IntroDataNpc, flags) == 0x5C && sizeof(IntroDataNpc) == 0x64));

}
