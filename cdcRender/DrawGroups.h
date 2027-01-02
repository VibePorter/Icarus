#pragma once
#include <cstdint>

namespace cdc {

// Parts of a mesh belong to a group, or if that is 0 to the one with the number of their material. Objects
// have a mask of the groups they hide, bit 0 for group 1. 0x60ABD0, 0x51A1A0
constexpr bool IsGroupHidden(uint32_t hidden, uint32_t group, uint32_t materialId) {
	const uint32_t id = group ? group : materialId;
	return hidden == ~0u || (id && id <= 32 && (hidden >> (id - 1) & 1));
}

}
