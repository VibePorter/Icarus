#pragma once
#include <cstddef>
#include <cstdint>

namespace dtp {

// How people shoot. Not used for the player
struct Burst {
	uint32_t burstsMin, burstsMax; // in one attack
	uint32_t shotsMin, shotsMax; // 8, in each
	float pauseMin, pauseMax; // 10, seconds after each
	uint32_t unknown18; // the first byte: also pauses after the last one
	float unknown1C;
};

struct BulletMark { // on one kind of surface
	uint16_t surface; // CollisionFace::surface, 0 for all others
	uint16_t pad2;
	int32_t picture; // 4, in GlobalLoading::marks, or -1 for none
	int32_t second; // 8, always -1 for guns
	float size; // C, from the middle to a side, at most
};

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
	uint32_t pad28[5];
	Burst bursts[5]; // 3C, what the AI chooses from. 0x7978C0
	uint32_t numBursts; // DC
	uint32_t padE0[7];
	// Retail has a second pointer to what comes after `kind`, so its offsets there are 4 less. 0x752130
	float noise; // FC, how far a shot is heard. 0x752E4A
	float noiseSilenced; // 100, the same with an upgrade, probably the silencer
	uint32_t pad104[5];
	float spreadMin; // 118, percent of the way from the middle of the picture to its side. 0x74D450
	float spreadMax; // 11C
	float spreadShot; // 120, how much each shot adds. 0x74F0C0
	float spreadMovement[2]; // 124, meaning not checked
	float spreadRecovery; // 12C, per second. 0x7522C0
	float spreadRings[7]; // 130, how often a bullet hits each of seven rings, from the middle. 0x761AA0
	uint32_t pad14C[238];
	float interval; // 504, seconds between shots. 0x74D540
	uint32_t pad508[14];
	float rangePeople; // 540, when people shoot. 0x78F950
	float nearestPeople; // 544
	float bandFar, bandNear; // 548, the distances that they like. 0x78FA00
	uint32_t pad550[5];
	float range; // 564
	uint32_t damageType; // 568, see HealthSystem
	uint32_t damageTypeSilenced; // 56C
	uint32_t pad570[4];
	float damage; // 580. 0x750590
	uint32_t pad584[71];
	uint32_t numMarks; // 6A0, what bullets leave in the level. 0x75388B
	BulletMark *marks; // 6A4
};

static_assert(offsetof(WeaponSettings, spreadMin) == 0x118 && offsetof(WeaponSettings, interval) == 0x504);
static_assert(sizeof(Burst) == 0x20 && offsetof(WeaponSettings, bursts) == 0x3C && offsetof(WeaponSettings, numBursts) == 0xDC);
static_assert(offsetof(WeaponSettings, noise) == 0xFC && offsetof(WeaponSettings, spreadMin) == 0x118);
static_assert(offsetof(WeaponSettings, rangePeople) == 0x540 && offsetof(WeaponSettings, bandNear) == 0x54C && offsetof(WeaponSettings, range) == 0x564 && offsetof(WeaponSettings, numMarks) == 0x6A0);
static_assert(sizeof(BulletMark) == 0x10 && (sizeof(void*) != 4 || sizeof(WeaponSettings) == 0x6A8));

}
