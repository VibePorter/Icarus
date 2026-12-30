#pragma once
#include <cstddef>
#include <cstdint>

namespace dtp {

// What a level says about a person. Only the voice is known. Serialized on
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
};

static_assert(sizeof(void*) != 4 || (offsetof(IntroDataNpc, voice) == 0x3C && sizeof(IntroDataNpc) == 0x4C));

}
