#pragma once
#include <vector>
#include "cdcScript/NativeValues.h"

// Methods of playerref, objective and mission, which use the current player, and of values whose
// game systems are missing
std::vector<cdc::NativeMethod> GetPlayerMethods();

// Functions of gamebase that change the whole game: the HUD and the level
std::vector<cdc::NativeMethod> GetGameMethods();
