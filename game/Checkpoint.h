#pragma once
#include "cdcMath/Math.h"

// The place that the game goes back to when the player dies, like the autosaves of retail (0x73E220). It is
// a copy in memory of what can change, so it ends with the program. See docs/CHECKPOINTS.md for what is in it.
//
// Each level begins with one that starts it over. Later ones follow from GAME_RequestCheckpoint.

struct CheckpointPlace {
	cdc::Vector3 feet;
	float yaw = 0.f;
	bool crouches = false;
};

void CHECKPOINT_LevelStarts(); // before it is loaded
// Once per frame before anything happens in it, while the player lives. Takes the one that was asked for if it can
void CHECKPOINT_Update(float seconds, const CheckpointPlace& place, bool stands);

// After the player died: first when the level was left, then when it is loaded again
void CHECKPOINT_RestorePlayer();
bool CHECKPOINT_RestoreLevel(CheckpointPlace& place); // false if the level just starts over
void CHECKPOINT_Clear();
