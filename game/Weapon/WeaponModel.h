#pragma once
#include <cstdint>
#include "ArmsMovement.h"
#include "EyeMovement.h"
#include "WeaponMotion.h"
#include "cdcMath/Math.h"

namespace cdc { struct Object; }
struct WeaponKind;

// Shows the arms of the player and the weapon, in front of the camera. See docs/WEAPONS.md

// `object` is that of the weapon in the hands. False as long as it is not loaded.
bool WEAPON_GetMotionLengths(const cdc::Object *object, WeaponMotion::Lengths& lengths);
ArmsMovement::Lengths WEAPON_GetMovementLengths(const cdc::Object *object);
ArmsMovement::Lengths WEAPON_GetUnarmedLengths(); // without a weapon

struct WeaponPicture {
	const WeaponKind& kind;
	const cdc::Object *object; // the same
	WeaponMotion::Kind motion;
	float seconds; // since that began
	float clock; // for what goes on and on
	bool empty; // the slide stays back
	const ArmsMovement& movement;
	float sinceShot; // seconds
	uint32_t shots;
};

// While a scene is recorded. The matrix goes from the world to the camera. Returns whether there is something to see.
bool WEAPON_DrawModel(const WeaponPicture& picture, const cdc::Matrix& view, const cdc::Vector& eyes);
// Where the eyes are in the same animations. With a weapon crouching uses the poses for standing, whose eyes move alike
EyePose WEAPON_GetEyes(const WeaponPicture& picture);
EyePose WEAPON_GetUnarmedEyes(const ArmsMovement& movement, bool crouched);
void WEAPON_ReleaseModel(); // before a level or the renderer goes away
