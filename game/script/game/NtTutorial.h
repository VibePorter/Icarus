#pragma once
#include <cstdint>

namespace cdc { class ScriptManager; }

void RegisterTutorials(cdc::ScriptManager& manager);

// The tutorial that a script offers to the player now, DTP id of a dtp::Tutorial. 0 for none
uint32_t TUTORIAL_Get();
void TUTORIAL_Done(); // the player has seen it. It is offered again when a script does so
