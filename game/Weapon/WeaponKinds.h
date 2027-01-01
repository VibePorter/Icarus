#pragma once
#include <cstdint>
#include <span>

// The weapons that work, with ids of data from the installed files. See docs/WEAPONS.md
// TODO: retail finds all of this through the item: the pickup names the ammunition at 40, the object in the hands
// the settings, and its animations the sounds.

struct WeaponCue { uint32_t sound; float at; }; // seconds since the movement began. Effects are placed by frames of 1/30 s
struct FlashParticle { uint32_t material; float size; uint8_t color[4]; int tiles; };

struct WeaponKind {
	const char *name; // for messages
	uint32_t pickup, ammo, settings;
	const char *object; // in the hands, brings the sounds
	bool isAutomatic; // fires as long as the trigger is held. Else each shot needs it
	uint32_t fireSound; // of each shot. Of an automatic weapon: of all of them, until it is ended
	const char *fireArchive; // has that sound, null if it comes with the object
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

// The effects of 10579, 10581 and 10582 say that the sound follows bone 2 or 4. TODO: all of these are heard from the camera
inline constexpr WeaponCue rifleReload[] {
	{10578, 0.f}, {10579, 0.f}, {10572, 8 / 30.f}, {10577, 16 / 30.f}, {10574, 38 / 30.f},
	{10575, 50 / 30.f}, {10573, 55 / 30.f}, {10576, 57 / 30.f}, {10581, 58 / 30.f},
	{10571, 62 / 30.f}, {10582, 88 / 30.f},
};
inline constexpr FlashParticle rifleFlash[] {
	{7351, 18.96f, {0x80, 0x50, 0x28, 0x20}, 2},
	{7659, 25.28f, {0x40, 0x28, 0x14, 0x08}, 2},
	{7658, 63.21f, {0x80, 0x50, 0x28, 0x80}, 1},
};

inline constexpr WeaponKind weaponKinds[] {
	{
		.name = "pistol", .pickup = 1531, .ammo = 1532, .settings = 7811, .object = "weapon_pistol_equip",
		.isAutomatic = false, .fireSound = 7621, .fireArchive = nullptr, .dryFireSounds = {7627, 7628},
		.drawCue = {7614, 1 / 30.f}, .holsterCue = {7615, 7 / 30.f},
		.reloadCues = pistolReload, .reloadSeconds = 27 * 200 / 3000.f, // keys, ticks of each, ticks per second
		.shake = 7643, .muzzle = {0.f, -52.3f, 17.1f}, .light = 7631, .particles = pistolFlash,
	},
	{
		.name = "combat rifle", .pickup = 10569, .ammo = 8562, .settings = 10658, .object = "weapon_combatrifle_equip",
		// 87988 is a Stitching: 8 shots in 0.96 s that repeat, and after the last one their end
		.isAutomatic = true, .fireSound = 87988, .fireArchive = "audio\\snds\\foley\\weapon\\rifle\\player\\combatrifle_rof1_lp.drm",
		.dryFireSounds = {7627, 7628},
		.drawCue = {10580, 10 / 30.f}, .holsterCue = {0, 0.f},
		.reloadCues = rifleReload, .reloadSeconds = 47 * 202 / 3000.f,
		.shake = 10584, .muzzle = {0.f, -87.7f, 15.1f}, .light = 10583, .particles = rifleFlash,
	},
};

// The same weapons in the hands of people, with settings of their own. The pickup names both objects (0x777020)
struct NpcWeapon {
	const char *name;
	uint32_t pickup, settings;
	const char *object; // brings the sound
	uint32_t fireSound;
	bool isLoop; // the sound, until the burst ends
	float reloadSeconds; // of the player. TODO: that of people is in their animations
};

inline constexpr NpcWeapon npcWeapons[] {
	{"pistol", 1531, 7914, "weapon_pistol_npc", 7869, false, weaponKinds[0].reloadSeconds},
	{"combat rifle", 10569, 10686, "weapon_combatrifle_npc", 10665, true, weaponKinds[1].reloadSeconds},
	{"combat rifle", 10570, 10686, "weapon_combatrifle_npc", 10665, true, weaponKinds[1].reloadSeconds},
};

constexpr const NpcWeapon *WEAPON_FindNpcWeapon(uint32_t pickup) { // null for anything else
	for (const NpcWeapon& weapon : npcWeapons)
		if (weapon.pickup == pickup)
			return &weapon;
	return nullptr;
}

constexpr const WeaponKind *WEAPON_FindKind(uint32_t pickup) { // null for anything else
	for (const WeaponKind& kind : weaponKinds)
		if (kind.pickup == pickup)
			return &kind;
	return nullptr;
}
