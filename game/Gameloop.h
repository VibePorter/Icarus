#pragma once
#include <cstdint>
#include "game/dtp/objecttypes/globaldatabase.h"

extern GlobalDatabase *globalDatabase;

namespace Gameloop {

enum class MainMenuAction : uint8_t {
	None = 0,
	StartNewGame = 1,
	ExitGame = 2,
	ReturnToTitle = 3
};

void InitiateLevelLoad(const char *baseAreaName, void *gameTracker);
void RequestMainMenuAction(MainMenuAction action);
MainMenuAction ConsumeMainMenuAction();

}
