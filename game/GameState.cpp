#include <algorithm>
#include <optional>
#include "GameState.h"
#include "cdcNative/game/NsGameBase.h"
#include "cdcResource/ScriptSection.h"
#include "cdcScript/ScriptManager.h"
#include "cdcSound/AudioMix.h"

using namespace cdc;

namespace {

int hudHidden = 0;
bool locked = false;
struct {
	float level = 0.f, target = 0.f, from = 0.f, duration = 0.f, elapsed = 0.f;
} fade; // slot 10 of 12 in retail, 0x197F678
std::optional<PlayerMove> move;
std::optional<LevelChange> levelChange;
bool checkpointRequested = false;
GCPtr<ScriptObject> globals;

}

void GAME_HideHud() { hudHidden++; }
void GAME_ShowHud() { hudHidden = std::max(hudHidden - 1, 0); }
bool GAME_IsHudHidden() { return hudHidden != 0; }
int GAME_GetHudHides() { return hudHidden; }

void GAME_Fade(bool black, float seconds) {
	fade.target = black ? 1.f : 0.f;
	fade.from = fade.level;
	fade.elapsed = 0.f;
	fade.duration = seconds;
	if (!(seconds > 0.001f)) // also not a number
		fade.level = fade.target;
}

bool GAME_IsFading() { return fade.level != fade.target; }

void GAME_UpdateFade(float seconds) {
	if (!GAME_IsFading())
		return;
	fade.elapsed += seconds;
	fade.level = fade.elapsed >= fade.duration ? fade.target :
		fade.from + (fade.target - fade.from) * (fade.elapsed / fade.duration);
}

float GAME_GetFade() { return fade.level; }

void GAME_LockPlayer(bool lock) { locked = lock; }
bool GAME_IsPlayerLocked() { return locked; }

void GAME_MovePlayer(uint32_t instance) { move = PlayerMove {instance}; }
void GAME_PlacePlayer(const float feet[3], float yaw) { move = PlayerMove {0, {feet[0], feet[1], feet[2]}, yaw}; }

bool GAME_TakeMove(PlayerMove& taken) {
	if (!move)
		return false;
	taken = *move;
	move.reset();
	return true;
}

bool GAME_IsMovePending() { return move.has_value(); }

void GAME_RequestCheckpoint() { checkpointRequested = true; }
bool GAME_IsCheckpointRequested() { return checkpointRequested; }
void GAME_CheckpointTaken() { checkpointRequested = false; }

void GAME_ChangeLevel(const LevelChange& change) { levelChange = change; }

bool GAME_TakeLevelChange(LevelChange& change) {
	if (!levelChange)
		return false;
	change = *levelChange;
	levelChange.reset();
	return true;
}

ScriptObject *GAME_GetGlobals() {
	if (globals)
		return globals.Get();
	auto *scripts = static_cast<ScriptSection*>(g_resolveSections[8]);
	ScriptType *type = scripts ? scripts->FindScript(ScriptManager::s_instance->globalsType) : nullptr;
	if (!type || !type->blob)
		return nullptr;
	globals = new NsGameObject(type);
	globals->Start();
	return globals.Get();
}

void GAME_Reset() {
	hudHidden = 0;
	locked = false;
	fade = {};
	move.reset();
	levelChange.reset();
	checkpointRequested = false;
	SetAudioMuted(false);
	if (globals)
		globals->Stop(); // its script goes with the level
	globals = nullptr;
}
