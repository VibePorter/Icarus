#pragma once
#include <cstddef>
#include <cstdint>

namespace dtp {

// A place where people take cover, ADMD 0x108 and 0x10C. The player uses lines instead, see markup.h. Serialized layout
struct CoverPoint {
	enum Flag : uint32_t {
		Left = 1, Right = 2, // one can lean out there, standing
		Over = 4,
		LowLeft = 8, LowRight = 0x10, // the same crouched
		Usable = 0x20,
	};
	float unknown0[4];
	float right[4], facing[4], up[4]; // 10, where the threat should be is `facing`
	float position[4]; // 40, on the floor
	uint32_t flags; // 50
	uint32_t unknown54;
	uint32_t state; // 58, bit 0 is set at run time if nobody may take it
	uint32_t unknown5C[5];
};

static_assert(offsetof(CoverPoint, position) == 0x40 && offsetof(CoverPoint, state) == 0x58 && sizeof(CoverPoint) == 0x70);

}
