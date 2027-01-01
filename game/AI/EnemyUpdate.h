#pragma once
#include "cdcMath/Math.h"

class Instance;

// People whose faction is hostile to the player: they look for the player, notice them, turn to them,
// and go where they saw them last. They shoot at a player in sight. See docs/ENEMIES.md.
// They also hear steps and shots.
// Once per frame. The player is null if there is none. The speed is that of steps that can be heard
void ENEMY_Update(Instance *player, cdc::VectorArg feet, cdc::VectorArg eyes, float speed, float seconds);
void ENEMY_HearShot(float radius); // the player shot, is heard in the next update
void ENEMY_Pause(); // ends the sound of shots, in every frame without an update
