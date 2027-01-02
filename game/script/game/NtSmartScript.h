#pragma once
#include <cstdint>
#include <functional>
#include <map>

namespace cdc { class ScriptManager; union DataValue; }

// The variables of the game by the id of their data, or on x86 also by its
// address, which pointers to them become. False or zero if it is not loaded or has another type.
bool GetGameBool(uint32_t id);
int32_t GetGameInt(uint32_t id);
void SetGameBool(uint32_t id, bool value);
void SetGameInt(uint32_t id, int32_t value);
// Run an authored smartscript reaction by DTP id. Returns false if it cannot be run.
bool ExecuteGameSmartScript(uint32_t id);

// For checkpoints: the current values by id. Restoring them comes before the level is loaded. A variable gets its
// value when it is used first, all others begin with their initial ones again
struct GameVariable { uint8_t type; uint32_t value; };
using GameVariables = std::map<uint32_t, GameVariable>;
GameVariables SaveGameVariables();
void RestoreGameVariables(const GameVariables& values);

// A function of scripts that makes a smartscript with a float of its own
void SMART_ReturnFloat(void*, int32_t, cdc::DataValue *args, void *result);

// What a smartscript is worth now, each time it is called. Zero once its variable is gone. Null for an empty one
// and for expressions, which are not implemented
std::function<float()> SMART_Follow(const void *smartscript);

void RegisterSmartScripts(cdc::ScriptManager& manager);
