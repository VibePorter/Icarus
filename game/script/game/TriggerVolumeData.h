#pragma once
#include <cstdint>

// What the intro of a trigger volume says about its shape. Plain numbers, so this is the serialized
// layout everywhere.
struct TriggerVolumeExtraData {
	static constexpr unsigned family = 0x52; // of the objects that have it
	enum Shape : uint8_t { BOX = 1, SPHERE = 2 };
	uint8_t pad0[0x18];
	uint8_t shape; // 18
	uint8_t pad19[3];
	float halfSize[3]; // 1C
	float radius; // 28
};
static_assert(sizeof(TriggerVolumeExtraData) == 0x2C);
