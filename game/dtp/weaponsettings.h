#pragma once
#include <cstddef>
#include <cstdint>

namespace dtp {

// How a primary weapon shoots, design_database/weaponsettings/*.weapon. The data goes on after what is here, and
// what the pads hold is not known or not used. Pointers in them are zero in native builds.
struct WeaponSettings {
	enum Kind : uint32_t { Bullets = 0 }; // other weapons throw things or have a beam

	uint32_t kind; // 0
	uint32_t pad4[5];
	uint32_t flags; // 18, 1 = reloads by itself when it is empty (0x74DEB0)
	uint32_t magazine; // 1C, rounds
	uint32_t pad20;
	uint32_t bullets; // 24, per shot
	uint32_t pad28[60];
	float spreadMin; // 118, percent of the way from the middle of the picture to its edge. 0x74D450
	float spreadMax; // 11C
	float spreadShot; // 120, how much each shot adds. 0x74F0C0
	float spreadMovement[2]; // 124, meaning not checked
	float spreadRecovery; // 12C, per second. 0x7522C0
	float spreadRings[7]; // 130, how often a bullet hits each of seven rings, from the middle. 0x761AA0
	uint32_t pad14C[238];
	float interval; // 504, seconds between shots. 0x74D540
	uint32_t pad508[23];
	float range; // 564
	uint32_t damageType; // 568, see HealthSystem
	uint32_t damageTypeSilenced; // 56C
	uint32_t pad570[4];
	float damage; // 580. 0x750590
};

static_assert(offsetof(WeaponSettings, spreadMin) == 0x118 && offsetof(WeaponSettings, interval) == 0x504);
static_assert(offsetof(WeaponSettings, range) == 0x564 && sizeof(WeaponSettings) == 0x584);

}
