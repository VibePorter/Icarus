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
std::optional<uint32_t> move;
std::optional<LevelChange> levelChange;
GCPtr<ScriptObject> globals;

}

void GAME_HideHud() { hudHidden++; }
void GAME_ShowHud() { hudHidden = std::max(hudHidden - 1, 0); }
bool GAME_IsHudHidden() { return hudHidden != 0; }

void GAME_LockPlayer(bool lock) { locked = lock; }
bool GAME_IsPlayerLocked() { return locked; }

void GAME_MovePlayer(uint32_t instance) { move = instance; }

bool GAME_TakeMove(uint32_t& instance) {
	if (!move)
		return false;
	instance = *move;
	move.reset();
	return true;
}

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
	move.reset();
	levelChange.reset();
	SetAudioMuted(false);
	if (globals)
		globals->Stop(); // its script goes with the level
	globals = nullptr;
}
