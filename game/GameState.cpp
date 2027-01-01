#include <algorithm>
#include <optional>
#include "GameState.h"
#include "cdcNative/game/NsGameBase.h"
#include "cdcResource/ScriptSection.h"
#include "cdcScript/ScriptManager.h"
#include "cdcSound/AudioMix.h"
#include "cdcSound/SoundGroups.h"
#include "cdcSound/SoundRooms.h"

using namespace cdc;

namespace {

int hudHidden = 0;
std::vector<uint32_t> hudGroups {1};
PlayerControls playerControls;
bool playerHidden = false;
std::optional<float> tilt;
bool locked = false;
struct {
	float level = 0.f, target = 0.f, from = 0.f, duration = 0.f, elapsed = 0.f;
} fade; // slot 10 of 12 in retail, 0x197F678
std::optional<PlayerMove> move;
std::optional<LevelChange> levelChange;
bool checkpointRequested = false;
GCPtr<ScriptObject> globals, scripting;

ScriptObject *create(GCPtr<ScriptObject>& object, uint32_t typeId) {
	if (object)
		return object.Get();
	auto *scripts = static_cast<ScriptSection*>(g_resolveSections[8]);
	ScriptType *type = scripts && typeId ? scripts->FindScript(typeId) : nullptr;
	if (!type || !type->blob)
		return nullptr;
	object = new NsGameObject(type);
	object->Start();
	return object.Get();
}

void release(GCPtr<ScriptObject>& object) {
	if (object)
		object->Stop();
	object = nullptr;
}

}

void GAME_HideHud() { hudHidden++; }
void GAME_ShowHud() { hudHidden = std::max(hudHidden - 1, 0); }
bool GAME_IsHudHidden() { return hudHidden != 0 || !GAME_GetHudGroup(); }
void GAME_SetHudGroup(uint32_t group) { hudGroups.assign(1, group); }
void GAME_PushHudGroup(uint32_t group) {
	if (hudGroups.size() < 64) // ours, in case a script never takes them back
		hudGroups.push_back(group);
}
void GAME_PopHudGroup() { // group 1 stays if it is the last one
	if (!hudGroups.empty() && !(hudGroups.size() == 1 && hudGroups[0] == 1))
		hudGroups.pop_back();
}
uint32_t GAME_GetHudGroup() { return hudGroups.empty() ? 0 : hudGroups.back(); }
const std::vector<uint32_t>& GAME_GetHudGroups() { return hudGroups; }
int GAME_GetHudHides() { return hudHidden; }

const PlayerControls& GAME_GetControls() { return playerControls; }
void GAME_SetControls(const PlayerControls& controls) { playerControls = controls; }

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

void GAME_HidePlayer(bool hidden) { playerHidden = hidden; }
bool GAME_IsPlayerHidden() { return playerHidden; }

void GAME_TiltPlayer(float pitch) { tilt = pitch; }
bool GAME_TakeTilt(float& pitch) {
	if (!tilt)
		return false;
	pitch = *tilt;
	tilt.reset();
	return true;
}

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

ScriptObject *GAME_GetGlobals() { return create(globals, ScriptManager::s_instance->globalsType); }
ScriptObject *GAME_GetScripting() { return create(scripting, ScriptManager::s_instance->scriptingType); }

void GAME_Reset() {
	hudHidden = 0;
	hudGroups = {1};
	playerControls = {};
	playerHidden = false;
	tilt.reset();
	locked = false;
	fade = {};
	move.reset();
	levelChange.reset();
	checkpointRequested = false;
	SetAudioMuted(false);
	gSoundGroups.Reset();
	gSoundRooms.Restore({});
	SOUND_SetReverb({});
	release(globals); // their scripts go with the level
	release(scripting);
}
