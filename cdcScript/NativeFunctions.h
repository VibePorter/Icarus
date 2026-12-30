#pragma once

namespace cdc {

class ScriptManager;

// Functions of corebase and gamebase, which all scripts of the game derive from. Only those that
// need no game objects are here. Scripts stop at the others.
void RegisterNativeFunctions(ScriptManager& manager);

}
