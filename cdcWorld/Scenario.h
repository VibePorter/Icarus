#pragma once
#include <cstdint>
#include <vector>
#include "cdcScript/GCObject.h"

struct StreamUnit;
class NsScenario;
class Scenario;

namespace dtp {

struct ScenarioUnit {
	const char *name; // of the unit that belongs to the scenario
	uint16_t unitId; // 4
	uint16_t parentUnitId; // 6, the level it is added to
};

struct Scenario {
	uint32_t scriptTypeId; // 0
	uint32_t count; // 4
	ScenarioUnit *units; // 8
	uint32_t keepsState; // C, only the first byte is used
};

static_assert(sizeof(void*) != 4 || (sizeof(ScenarioUnit) == 8 && sizeof(Scenario) == 0x10));

}

// A scenario adds objects to levels while it is active, for example the people of a conversation.
// Its units are loaded with it, or before that if a script preloads them. The database has the
// scenarios of all levels, and a script object for each of them.
class Scenario {
public:
	const uint32_t id;
	bool active = false; // 8
	bool preloaded = false; // 9
	cdc::GCPtr<NsScenario> script; // C

	explicit Scenario(uint32_t id) : id(id) {}
	const dtp::Scenario *GetData() const; // null once the database is unloaded

	void Preload();
	bool Start(); // false if it is active
	bool Stop(bool save); // false if it is not active. The objects leave with the next SCENARIO_Update

	void LoadUnits(StreamUnit *parent);
};

// Creates the scenarios. Their scripts start at once and can start scenarios. Does nothing if
// they exist. False without a usable database.
bool SCENARIO_LoadDatabase();
void SCENARIO_Create(const std::vector<uint32_t>& ids); // the part that needs no file, for data that is loaded
void SCENARIO_Destroy(); // removes the scenarios with their units

const std::vector<Scenario*>& SCENARIO_GetAll();
Scenario *SCENARIO_Find(uint32_t id);
void SCENARIO_LevelLoaded(StreamUnit *level); // adds the units of the preloaded scenarios
void SCENARIO_Update(); // once per frame, after the scripts
