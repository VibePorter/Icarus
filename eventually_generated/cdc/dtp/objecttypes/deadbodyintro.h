#pragma once
#include <cstdint>
#include "uberobject.h"

namespace dtp {

// What the intro of a body says, as the constructor of its items reads it (0x6CF590)
struct IntroDataDeadBody {
	static constexpr uint32_t kType = 0x40C, family = 0x55;
	uint32_t type; // 0
	uint32_t numItems; // 4
	LootItem *items; // 8
};

}
