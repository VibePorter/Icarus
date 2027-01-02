#pragma once
#include <cstdint>

// What the player can do and see at the moment. Levels and scripts choose it: some of the tutorials
// have no weapon, for example. Without the data everything works and is shown.

enum class Control { Walk, Strafe, LookSideways, LookUp, Jump, Crouch, Sprint, Fire, Reload, Holster, Use, Cover };

// Whether an input map, by the id of its data, has one of the logic inputs for it. 0x4ACBA0
bool CONTROLS_Allows(uint32_t inputMap, Control control);

// Parts of the HUD, by their place in the list of movies of GlobalScaleformDatabase
enum class HudPart : uint32_t { Health = 18, Reticle = 25, Weapon = 26, UsePrompt = 27 };

// Whether a group of the table has it. A group that is not in the table has nothing. 0x81D080
bool HUD_Shows(uint32_t table, uint32_t group, HudPart part);
