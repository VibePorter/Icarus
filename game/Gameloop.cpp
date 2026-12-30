#include "Gameloop.h"
#include "cdcWorld/stream.h"

GlobalDatabase *globalDatabase = nullptr;
static Gameloop::MainMenuAction pendingMainMenuAction = Gameloop::MainMenuAction::None;

namespace Gameloop {

void RequestMainMenuAction(MainMenuAction action) {
	if (pendingMainMenuAction == MainMenuAction::None)
		pendingMainMenuAction = action;
}

MainMenuAction ConsumeMainMenuAction() {
	const MainMenuAction action = pendingMainMenuAction;
	pendingMainMenuAction = MainMenuAction::None;
	return action;
}

void InitiateLevelLoad(const char *baseAreaName, void *gameTracker) {
	// TODO
	STREAM_LevelLoadAndInit(baseAreaName);
	// TODO
}

}
