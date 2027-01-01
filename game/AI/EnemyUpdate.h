#pragma once
#include "cdcMath/Math.h"

class Instance;

// People whose faction is hostile to the player: they look for the player, notice them, turn to them,
// and go where they saw them last. They do not attack yet, see docs/ENEMIES.md.
// Once per frame. The player is null if there is none
void ENEMY_Update(Instance *player, cdc::VectorArg feet, cdc::VectorArg eyes, float seconds);
