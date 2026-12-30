#pragma once
#include <cstdint>

namespace cdc { class ScriptManager; }

// The variables of the game by the id of their data, or on x86 also by its
// address, which pointers to them become. False or zero if it is not loaded or has another type.
bool GetGameBool(uint32_t id);
int32_t GetGameInt(uint32_t id);
void SetGameBool(uint32_t id, bool value);
void SetGameInt(uint32_t id, int32_t value);

void RegisterSmartScripts(cdc::ScriptManager& manager);
