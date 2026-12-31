#pragma once
#include <vector>
#include "NativeValues.h"

namespace cdc {

class ScriptManager;

// Functions of corebase and gamebase, which all scripts of the game derive from. Only those that
// need no game objects are here. Scripts stop at the others.
// gameMethods are functions of gamebase that the game has
void RegisterNativeFunctions(ScriptManager& manager, std::vector<NativeMethod> gameMethods = {});

}
