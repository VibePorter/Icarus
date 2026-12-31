#pragma once
#include <cstdint>
#include "cdcMath/Math.h"

// Connects the pistol of the player to the level, the items and the sounds. Called once per frame, not while the
// game is paused.
struct WeaponView {
	cdc::Vector position, forward, right, up;
	float edge; // tangent of the angle between the middle and the upper edge of the picture
};
struct WeaponKeys { bool fire = false, reload = false, holster = false; }; // pressed in this frame

void WEAPON_Update(float seconds, const WeaponView& view, const WeaponKeys& keys);

// Not from retail: for levels that are loaded directly, where the player may start without it
void WEAPON_GivePistol();

struct WeaponHud {
	uint32_t loaded, reserve;
	bool reloading;
	float spread; // 1 = from the middle to the upper edge of the picture
};
bool WEAPON_GetHud(WeaponHud& hud); // false if no weapon is drawn
