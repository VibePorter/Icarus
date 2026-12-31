#pragma once
#include <cstdint>

namespace cdc { class ResolveObject; }

struct StreamUnitPortal {
	char name[128];
	uint16_t word80;
	uint16_t signal_index;
	uint16_t word84; // see STREAM_LoadLevel
	uint16_t patchIntoSignalDwordC;
	uint32_t dword88;
	uint32_t dword8C;
	cdc::ResolveObject *resolveObject90_maybe;
	uint32_t dword94;
	uint32_t dword98;
	uint32_t dword9C;
	uint32_t dwordA0;
	uint32_t dwordA4;
	uint32_t dwordA8;
	uint32_t dwordAC;
	uint32_t dwordB0;
	uint32_t dwordB4;
	uint32_t dwordB8;
	uint32_t dwordBC;
	uint32_t paddingC0[16];
};

static_assert(sizeof(void*) != 4 || sizeof(StreamUnitPortal) == 0x100);

namespace dtp { struct Intro; }
struct StreamUnit;
extern StreamUnit StreamTracker[80];

struct UIActions;
void buildUnitsUI(UIActions&);
void STREAM_Init();
StreamUnit *STREAM_GetStreamUnitWithName(const char *name);
void STREAM_FreeResources();
StreamUnit *STREAM_GetStreamUnitWithID(int32_t id);
void STREAM_RemoveInstancesWithIDInInstanceList(StreamUnit *streamUnit, bool doSave);
void STREAM_DumpUnit(StreamUnit *unit, bool doSave);
void STREAM_DumpAllLevels(int32_t, bool);
StreamUnit *STREAM_LevelLoadAndInit(const char *baseAreaName);
// Loads a unit of a scenario into a level that is loaded. It is hidden at first. Returns the unit if
// it is there already, and null if it has no file or there are too many units.
StreamUnit *STREAM_LoadScenarioUnit(const char *name, StreamUnit *parent, uint32_t scenarioId);
// Loads the levels next to this one that are only there to be seen, such as the city behind windows. Like
// units of scenarios they get their objects from STREAM_UpdateScenarioUnits, and go with the level.
void STREAM_LoadBackgrounds(StreamUnit *unit);
void STREAM_UpdateScenarioUnits(); // finishes loading them and adds the objects of those not hidden
bool STREAM_IsLoading(); // whether units still have to come that a scenario shows
bool STREAM_LevelExists(const char *name);
// The levels that are loaded from now on start at the spawn point with this id, if they have it. 0 for none
void STREAM_SetSpawnPoint(uint32_t id);
const dtp::Intro *STREAM_GetSceneSpawn(const StreamUnit& unit);
// Intro::extraData1 in the layout that the object family expects. Null if absent or malformed.
void *STREAM_GetIntroExtraData(dtp::Intro *intro, uint32_t family);
// The unit that holds what the whole region of a level shares, null if it names none
const char *STREAM_GetMasterUnitName(StreamUnit *unit);

const char *unitNameById(uint32_t);
