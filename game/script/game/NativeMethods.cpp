#include <cstdio>
#include <cstring>
#include "NativeMethods.h"
#include "cdcNative/game/NsInstance.h"
#include "cdcResource/DTPTypes.h"
#include "cdcScript/ScriptExec.h"
#include "cdcScript/ScriptStorage.h"
#include "cdcWorld/Instance.h"
#include "game/DX3Player.h"
#include "game/ObjectiveManager.h"
#include "game/dtp/objective.h"

using namespace cdc;

static DX3Player *currentPlayer() {
	return PlayerPair::s_pair ? PlayerPair::s_pair->getPlayer() : nullptr;
}

static void returnBool(void *result, bool value) { *static_cast<uint8_t*>(result) = value; }

static void playerGet(void*, int32_t, DataValue*, void *result) {
	DX3Player *player = currentPlayer();
	Instance *instance = player ? player->instance : nullptr;
	GCAssign<GCObject>(*static_cast<GCObject**>(result), instance ? instance->m_scriptObject.Get() : nullptr);
}

static void playerIndex(void*, int32_t, DataValue*, void *result) { // always 1 in retail
	const int32_t index = 1;
	memcpy(result, &index, 4);
}

static void playerExists(void*, int32_t, DataValue*, void *result) {
	DX3Player *player = currentPlayer();
	returnBool(result, player && player->instance);
}

// Lets the script wait until there is a player in the level. 0x4DF060
class WaitForPlayer final : public NativeSequence {
	bool IsActive() override {
		DX3Player *player = currentPlayer();
		return !player || !player->instance;
	}
};

static void playerWait(void*, int32_t, DataValue*, void *result) {
	static_cast<std::unique_ptr<NativeSequence>*>(result)->reset(new WaitForPlayer);
}

// Objectives and missions. The second word of the value is the id of their data. Retail keeps a
// pointer in the first one, here they are looked up each time. If the data is not loaded nothing
// is created: it counts as not assigned and cannot change.

static uint32_t idOf(const void *value) {
	uint32_t id;
	memcpy(&id, static_cast<const uint8_t*>(value) + 4 * slotScale, 4);
	return id;
}

static Objective *find(const void *value, Objective*) {
	DX3Player *player = currentPlayer();
	return player && player->objectiveManager ? player->objectiveManager->getOrCreateObjective(idOf(value)) : nullptr;
}

static Mission *find(const void *value, Mission*) {
	DX3Player *player = currentPlayer();
	return player && player->objectiveManager && getDtp<dtp::Mission>(idOf(value)) ?
		player->objectiveManager->getMission(idOf(value)) : nullptr;
}

template<class T, ObjectiveState state> void isInState(void *value, int32_t, DataValue*, void *result) {
	const T *found = find(value, static_cast<T*>(nullptr));
	returnBool(result, found ? found->isInState(state) : state == ObjectiveState::kNotAssigned);
}

template<class T, ObjectiveState state, bool force> void changeState(void *value, int32_t, DataValue*, void*) {
	if (T *found = find(value, static_cast<T*>(nullptr)))
		found->stateTransition(state, force);
	else
		fprintf(stderr, "Script: objective or mission %x is not loaded, its state does not change\n", idOf(value));
}

std::vector<NativeMethod> GetPlayerMethods() {
	using enum ObjectiveState;
	return {
		{"playerref", 0, playerGet},
		{"playerref", 2, playerIndex},
		{"playerref", 3, playerExists},
		{"playerref", 4, playerWait},

		{"objective", 2, changeState<Objective, kInProgress, false>},
		{"objective", 3, changeState<Objective, kCancelled, false>},
		{"objective", 4, changeState<Objective, kCompleted, false>},
		{"objective", 5, changeState<Objective, kFailed, false>},
		{"objective", 6, changeState<Objective, kDeleted, false>},
		{"objective", 7, changeState<Objective, kCancelled, true>},
		{"objective", 8, isInState<Objective, kNotAssigned>},
		{"objective", 9, isInState<Objective, kInProgress>},
		{"objective", 10, isInState<Objective, kCancelled>},
		{"objective", 11, isInState<Objective, kCompleted>},
		{"objective", 12, isInState<Objective, kFailed>},
		{"objective", 13, isInState<Objective, kDeleted>},

		{"mission", 2, isInState<Mission, kNotAssigned>},
		{"mission", 3, isInState<Mission, kInProgress>},
		{"mission", 4, isInState<Mission, kCancelled>},
		{"mission", 5, isInState<Mission, kCompleted>},
		{"mission", 6, isInState<Mission, kFailed>},
		{"mission", 8, changeState<Mission, kInProgress, true>},
		{"mission", 9, changeState<Mission, kCompleted, true>},
		{"mission", 10, changeState<Mission, kFailed, true>},
		{"mission", 11, changeState<Mission, kDeleted, true>},
		{"mission", 12, changeState<Mission, kCancelled, false>},
	};
}
