#pragma once
#include <vector>
#include "cdcScript/NativeValues.h"

// Methods of playerref, objective and mission. They use the current player.
std::vector<cdc::NativeMethod> GetPlayerMethods();
