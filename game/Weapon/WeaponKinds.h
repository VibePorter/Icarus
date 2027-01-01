#pragma once
#include <cstdint>
#include <span>

// The weapons that work, with ids of data from the installed files. See docs/WEAPONS.md
// TODO: retail finds all of this through the item: the pickup names the ammunition at 40, the object in the hands
// the settings, and its animations the sounds.

struct WeaponCue { uint32_t sound; float at; }; // seconds since the movement began. Effects are placed by frames of 1/30 s
struct FlashParticle { uint32_t material; float size; uint8_t color[4]; int tiles; };

// Fire that goes on while the trigger is held: one long sound of many shots, and another one for its end.
// Sound of type 16 (Stitching), which cdcSound cannot play yet
struct WeaponFireLoop {
	const char *archive; // has both waves
	uint32_t shots, end; // ids of waves
	float firstSwitch, interval; // where the first may go over to the second, in seconds
};

struct WeaponKind {
	const char *name; // for messages
	uint32_t pickup, ammo, settings;
	const char *object; // in the hands, brings the sounds
	uint32_t fireSound; // of each shot, or
	const WeaponFireLoop *fireLoop; // null if each shot needs the trigger
	uint32_t dryFireSounds[2]; // the second one when the trigger comes back
	WeaponCue drawCue, holsterCue; // sound 0 for none
	std::span<const WeaponCue> reloadCues;
	float reloadSeconds;
	uint32_t shake;
	// The end of the barrel, measured on the model: its foremost vertices, and the axis of the silencer
	float muzzle[3];
	uint32_t light; // .dlfxdata
	std::span<const FlashParticle> particles; // flames to the front, fireball, glow
};

inline constexpr WeaponCue pistolReload[] {{7617, 6 / 30.f}, {7616, 24 / 30.f}, {7612, 28 / 30.f}, {7619, 35 / 30.f}}; // out, in, clip in, slide
inline constexpr FlashParticle pistolFlash[] {
	{7351, 18.96f, {0x80, 0x50, 0x28, 0x80}, 2},
	{7659, 31.61f, {0x40, 0x28, 0x14, 0x20}, 2},
	{7658, 63.21f, {0x80, 0x50, 0x28, 0x80}, 1},
};

// Without the three sounds that have conditions (10579, 10581 and 10582)
inline constexpr WeaponCue rifleReload[] {
	{10578, 0.f}, {10572, 8 / 30.f}, {10577, 16 / 30.f}, {10574, 38 / 30.f},
	{10575, 50 / 30.f}, {10573, 55 / 30.f}, {10576, 57 / 30.f}, {10571, 62 / 30.f},
};
inline constexpr FlashParticle rifleFlash[] {
	{7351, 18.96f, {0x80, 0x50, 0x28, 0x20}, 2},
	{7659, 25.28f, {0x40, 0x28, 0x14, 0x08}, 2},
	{7658, 63.21f, {0x80, 0x50, 0x28, 0x80}, 1},
};
// Sound 87988, CombatRifle_ROF1_lp: 8 shots in 0.96 s
inline constexpr WeaponFireLoop rifleFire {
	"audio\\snds\\foley\\weapon\\rifle\\player\\combatrifle_rof1_lp.drm", 3047, 3048, 0.06f, 0.12f
};

inline constexpr WeaponKind weaponKinds[] {
	{
		.name = "pistol", .pickup = 1531, .ammo = 1532, .settings = 7811, .object = "weapon_pistol_equip",
		.fireSound = 7621, .fireLoop = nullptr, .dryFireSounds = {7627, 7628},
		.drawCue = {7614, 1 / 30.f}, .holsterCue = {7615, 7 / 30.f},
		.reloadCues = pistolReload, .reloadSeconds = 27 * 200 / 3000.f, // keys, ticks of each, ticks per second
		.shake = 7643, .muzzle = {0.f, -52.3f, 17.1f}, .light = 7631, .particles = pistolFlash,
	},
	{
		.name = "combat rifle", .pickup = 10569, .ammo = 8562, .settings = 10658, .object = "weapon_combatrifle_equip",
		.fireSound = 0, .fireLoop = &rifleFire, .dryFireSounds = {7627, 7628},
		.drawCue = {10580, 10 / 30.f}, .holsterCue = {0, 0.f},
		.reloadCues = rifleReload, .reloadSeconds = 47 * 202 / 3000.f,
		.shake = 10584, .muzzle = {0.f, -87.7f, 15.1f}, .light = 10583, .particles = rifleFlash,
	},
};

constexpr const WeaponKind *WEAPON_FindKind(uint32_t pickup) { // null for anything else
	for (const WeaponKind& kind : weaponKinds)
		if (kind.pickup == pickup)
			return &kind;
	return nullptr;
}
