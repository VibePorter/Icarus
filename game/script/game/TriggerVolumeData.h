#pragma once
#include <cstdint>

// What the intro of a trigger volume or plane says about its shape. A plane spans the first and the third size. Plain numbers, so this is the serialized
// layout everywhere.
struct TriggerVolumeExtraData {
	static constexpr unsigned family = 0x52; // of the objects that have it
	static constexpr unsigned planeFamily = 0; // planes have none, so their data is not converted or checked
	enum Shape : uint8_t { BOX = 1, SPHERE = 2 };
	uint8_t pad0[0x18];
	uint8_t shape; // 18
	uint8_t pad19[3];
	float halfSize[3]; // 1C
	float radius; // 28
	static constexpr unsigned plainSize = 0x2C; // the rest can be missing
	uint8_t oneSided; // 2C, of planes
	uint8_t pad2D[3];
	static constexpr unsigned planeSize = 0x30;
	uint8_t pad30[0x44 - 0x30];
	float playerDamage; // 44, in a second. Of fires, in other scripts these are other things
	float playerEnergy; // 48
	float peopleDamage; // 4C
	unsigned damageType; // 50
	unsigned unknown54; // also part of the damage
};
static_assert(sizeof(TriggerVolumeExtraData) == 0x58);
