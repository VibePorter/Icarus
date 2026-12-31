#pragma once
#include <cstdint>
#include "cdcScript/GCObject.h"
#include "cdcScript/ScriptObject.h"

// What scripts and sequencer graphs ask of the whole game. The main loop does it.

// Shows it again only after as many calls as hid it. Retail counts as well, 0x73D3B0 and 0x73D3F0
void GAME_HideHud();
void GAME_ShowHud();
bool GAME_IsHudHidden();
int GAME_GetHudHides(); // how often

// Makes the picture black or clear again over a time, 0 for at once. Later calls go on from what is seen. 0x59EB10
void GAME_Fade(bool black, float seconds);
bool GAME_IsFading();
void GAME_UpdateFade(float seconds); // once per frame, not while the game is paused. 0x59ECD0
float GAME_GetFade(); // 0 clear to 1 black

// Takes the input of the player away: walking, looking and using things. Not counted. 0x7875B0, 0x7875C0
void GAME_LockPlayer(bool locked);
bool GAME_IsPlayerLocked();

// To where an instance is placed in its level. 0x789260
void GAME_MovePlayer(uint32_t instance);
// To a place, looking along (sin yaw, -cos yaw). The last request counts, also between the two
struct PlayerMove {
	uint32_t instance = 0; // or 0 for the place
	float feet[3] {};
	float yaw = 0.f;
};
void GAME_PlacePlayer(const float feet[3], float yaw);
bool GAME_TakeMove(PlayerMove& move); // once per request
bool GAME_IsMovePending();

struct LevelChange {
	uint32_t unit; // number in the list of units
	uint32_t spawnPoint; // id of its instance, 0 for the usual one
};
void GAME_ChangeLevel(const LevelChange& change); // 0x78A8C0, once the scripts of this frame are done
bool GAME_TakeLevelChange(LevelChange& change);

// Asks for a checkpoint, which is taken once nothing is in its way (Checkpoint.h). 0x73D0C0 and 0x73BF20
void GAME_RequestCheckpoint();
bool GAME_IsCheckpointRequested();
void GAME_CheckpointTaken();

// The script object with the variables of the game. It is created when it is first asked for, null
// if its script is not loaded. 0x4E1410
cdc::ScriptObject *GAME_GetGlobals();

// When a level is left. Nothing of the above goes on in the next one
void GAME_Reset();
