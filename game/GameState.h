#pragma once
#include <cstdint>
#include <vector>
#include "cdcScript/GCObject.h"
#include "cdcScript/ScriptObject.h"

// What scripts and sequencer graphs ask of the whole game. The main loop does it.

// Shows it again only after as many calls as hid it. Retail counts as well, 0x73D3B0 and 0x73D3F0
void GAME_HideHud();
void GAME_ShowHud();
bool GAME_IsHudHidden(); // also if the group says so
// The parts of it that are shown, as a stack. Group 0 has none. For the others see PlayerControls.h
void GAME_SetHudGroup(uint32_t group); // 0x81DE20
void GAME_PushHudGroup(uint32_t group); // 0x81DE80
void GAME_PopHudGroup(); // 0x81DF00
uint32_t GAME_GetHudGroup();
const std::vector<uint32_t>& GAME_GetHudGroups(); // the last one counts
int GAME_GetHudHides(); // how often

// What the player can do and see, see PlayerControls.h. The spawn point says it, and scripts change it
struct PlayerControls {
	uint32_t inputMap = 0; // id, 0 if everything works. 12F8 of the player
	uint32_t fallInputMap = 0; // instead of it, while a script says so
	uint32_t hudTable = 0; // id. 12D0
	bool pacific = false; // 130D
};
const PlayerControls& GAME_GetControls();
void GAME_SetControls(const PlayerControls& controls);

// Makes the picture black or clear again over a time, 0 for at once. Later calls go on from what is seen. 0x59EB10
void GAME_Fade(bool black, float seconds);
bool GAME_IsFading();
void GAME_UpdateFade(float seconds); // once per frame, not while the game is paused. 0x59ECD0
float GAME_GetFade(); // 0 clear to 1 black

// Takes the input of the player away: walking, looking and using things. Not counted. 0x7875B0, 0x7875C0
void GAME_LockPlayer(bool locked);
bool GAME_IsPlayerLocked();
// The arms and the weapon, for cinematics with somebody else in the place of the player. 0x7B9A60
void GAME_HidePlayer(bool hidden);
bool GAME_IsPlayerHidden();
// Lets the player look up or down, in radians. 0x7B9340
void GAME_TiltPlayer(float pitch);
bool GAME_TakeTilt(float& pitch); // once per request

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
// The same for the one that creates controllers, 0x77DCE0
cdc::ScriptObject *GAME_GetScripting();

// When a level is left. Nothing of the above goes on in the next one
void GAME_Reset();
