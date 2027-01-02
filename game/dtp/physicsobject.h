#pragma once
#include <cstddef>
#include <cstdint>

namespace dtp {

// Settings of objects that physics move, for example crates. Used as they are in the file, so only for reading
struct PhysicsObject {
	enum : uint16_t { Family = 0x20, Marker = 0xB00B };
	uint16_t version, family, marker, type;
	uint32_t unknown8[6];
	uint8_t isCover; // 20, one can hide at its sides. 0x6FED10
	uint8_t turnsCover; // 21, its line turns with whoever comes near (0x700E20)
};

static_assert(offsetof(PhysicsObject, isCover) == 0x20);

}
