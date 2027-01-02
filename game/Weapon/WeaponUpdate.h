#pragma once
#include <cstdint>
#include "ArmsMovement.h"
#include "cdcMath/Math.h"

struct CollisionHit;
struct GlobalLoading;
namespace dtp { struct WeaponSettings; struct CameraShake; }

// Connects the weapon of the player to the level, the items and the sounds. Called once per frame, not while the
// game is paused.
struct WeaponView {
	cdc::Vector position, forward, right, up;
	float edge; // tangent of the angle between the middle and the side of the picture, 0x761AA0
	ArmsMovement::Player moves {};
};
struct WeaponKeys {
	bool fire = false, reload = false, holster = false; // pressed in this frame
	bool fireHeld = false;
};

void WEAPON_Initialize(const GlobalLoading& loading); // has the pictures of holes, must outlive the rest
void WEAPON_Update(float seconds, const WeaponView& view, const WeaponKeys& keys);
// What a bullet leaves where it hits, also one of somebody else: the mark, the sound and the particles
void WEAPON_ShowHit(const dtp::WeaponSettings& settings, const CollisionHit& hit, cdc::VectorArg at, bool isPerson);
void WEAPON_Pause(); // ends the sound of shots, in every frame without an update

// Shows the arms, the weapon and what bullets left behind, while a scene is recorded. The matrix goes from the
// world to the camera, and neither is shaken by shots: the arms
// stay where they are.
void WEAPON_Draw(const cdc::Matrix& view, const cdc::Vector& eyes, bool withArms);
// The eyes bob with the steps, in the picture only. Call before WEAPON_ShakeCamera.
void WEAPON_MoveEyes(cdc::Matrix& view, cdc::Vector& eyes);
// A shot pushes the camera for a moment, but not where the player looks and aims. Call after WEAPON_Update.
void WEAPON_ShakeCamera(cdc::Matrix& view, cdc::Vector& eyes);
void WEAPON_Shake(const dtp::CameraShake& shake); // starts another one, for example of an explosion
void WEAPON_LeaveLevel(); // before its objects are released, and before the renderer goes away

// Not from retail: for levels that are loaded directly, where the player may start without one. Takes out the one there is
void WEAPON_GivePistol();

struct WeaponHud {
	uint32_t loaded, reserve;
	bool reloading;
	float spread; // 1 = from the middle to the side of the picture
	bool shown; // the arms and the weapon were drawn in the last picture
	bool endless; // the reserve does not count
};
bool WEAPON_GetHud(WeaponHud& hud); // false if no weapon is drawn
