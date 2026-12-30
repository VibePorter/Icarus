#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include "Scenario.h"
#include "stream.h"
#include "StreamUnit.h"
#include "cdcFile/FileHelpers.h"
#include "cdcFile/FileSystem.h"
#include "cdcGameShell/cdcGameShell.h"
#include "cdcNative/game/NsScenario.h"
#include "cdcResource/DTPTypes.h"
#include "cdcResource/Resolve.h"
#include "cdcResource/ResolveObject.h"
#include "cdcResource/ScriptSection.h"
#include "cdcScript/NativeScriptType.h"
#include "cdcScript/NativeValues.h"
#include "cdcScript/Skipped.h"

using namespace cdc;

static std::vector<Scenario*> scenarios;
static std::vector<StreamUnit*> unloads; // of scenarios that stopped since the last update
static ResolveObject *database;

const dtp::Scenario *Scenario::GetData() const { return getDtp<dtp::Scenario>(id); }

static bool isLoaded(const StreamUnit& unit) { return unit.used == 1 && unit.level; }

void Scenario::LoadUnits(StreamUnit *parent) {
	const dtp::Scenario *data = GetData();
	if (!data || !data->units)
		return;
	for (uint32_t i = 0; i < data->count; i++) {
		const auto& entry = data->units[i];
		if (!entry.name || entry.parentUnitId != parent->StreamUnitID)
			continue;
		StreamUnit *unit = STREAM_LoadScenarioUnit(entry.name, parent, id);
		if (unit && active && unit->scenarioId == id)
			unit->hidden = false;
	}
}

void Scenario::Preload() { // 0x5B15D0
	if (active)
		return;
	preloaded = true;
	for (auto& unit : StreamTracker)
		if (isLoaded(unit) && !unit.coreUnit)
			LoadUnits(&unit);
}

bool Scenario::Start() { // 0x5B1670
	if (active)
		return false;
	if (!preloaded)
		Preload();
	for (auto& unit : StreamTracker)
		if (unit.used == 1 && unit.scenarioId == id)
			unit.hidden = false;
	// TODO: retail restores the states of its objects that Stop has saved (0x5AC5C0)
	active = true;
	if (const char *trace = std::getenv("ICARUS_MENU_SMOKE"); trace && !std::strcmp(trace, "first-level"))
		std::fprintf(stderr, "First-level scenario id=%x state=started\n", id);
	return true;
}

// Retail does not keep the units either if it starts again before the update.
bool Scenario::Stop(bool save) { // 0x5B17E0
	if (!active)
		return false;
	bool any = false;
	for (auto& unit : StreamTracker)
		if (unit.used == 1 && unit.scenarioId == id) {
			any = true;
			if (std::find(unloads.begin(), unloads.end(), &unit) == unloads.end())
				unloads.push_back(&unit);
		}
	if (any && save)
		reportSkipped<"saving the state of the objects of a scenario">();
	active = false;
	preloaded = false;
	if (const char *trace = std::getenv("ICARUS_MENU_SMOKE"); trace && !std::strcmp(trace, "first-level"))
		std::fprintf(stderr, "First-level scenario id=%x state=stopped\n", id);
	return true;
}

const std::vector<Scenario*>& SCENARIO_GetAll() { return scenarios; }

Scenario *SCENARIO_Find(uint32_t id) {
	for (Scenario *scenario : scenarios)
		if (scenario->id == id)
			return scenario;
	return nullptr;
}

void SCENARIO_Create(const std::vector<uint32_t>& ids) { // 0x4E2100
	auto *scripts = static_cast<ScriptSection*>(g_resolveSections[8]);
	for (uint32_t id : ids) {
		const auto *data = getDtp<dtp::Scenario>(id);
		if (!data || SCENARIO_Find(id))
			continue;
		ScriptType *type = scripts ? scripts->FindScript(data->scriptTypeId) : nullptr;
		if (!type || !FindNativeBase(type, "scenario"))
			continue;
		auto *script = static_cast<NsScenario*>(type->CreateObject());
		if (!script)
			continue;
		auto *scenario = new Scenario(id);
		scenario->script = script;
		script->m_scenario = scenario;
		scenarios.push_back(scenario); // before its script runs, which can look for it
		script->Start();
	}
}

bool SCENARIO_LoadDatabase() { // 0x4E2380
	if (database)
		return !scenarios.empty();
	char path[256];
	GameShell::LOAD_ObjectFileName(path, "scenario_database");
	std::vector<uint32_t> ids;
	if (getDefaultFileSystem()->FileExists(path)) {
		database = ResolveObject::create(path, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, 0, FileRequest::NORMAL);
		getDefaultFileSystem()->processAll();
	}
	if (!database || !database->readRootIds(ids)) {
		fprintf(stderr, "No usable scenario database, scripts find no scenarios\n");
		Resolve::Release(database);
		database = nullptr;
		return false;
	}
	SCENARIO_Create(ids);
	return !scenarios.empty();
}

void SCENARIO_Destroy() { // 0x4E1E90
	for (Scenario *scenario : scenarios)
		scenario->script->Stop();
	for (Scenario *scenario : scenarios) {
		scenario->script->m_scenario = nullptr; // it lives until the next collection
		for (auto& unit : StreamTracker)
			if (unit.used == 1 && unit.scenarioId == scenario->id)
				STREAM_DumpUnit(&unit, false);
		delete scenario;
	}
	scenarios.clear();
	unloads.clear();
	Resolve::Release(database);
	database = nullptr;
}

void SCENARIO_LevelLoaded(StreamUnit *level) { // 0x4E1A70
	if (level->coreUnit)
		return;
	for (size_t i = 0; i < scenarios.size(); i++)
		if (scenarios[i]->preloaded)
			scenarios[i]->LoadUnits(level);
}

void SCENARIO_Update() { // 0x4E2250
	const auto stopped = std::move(unloads); // scripts of units can stop others
	unloads.clear();
	for (StreamUnit *unit : stopped)
		if (unit->used == 1 && unit->scenarioId) // or it went with its level
			STREAM_DumpUnit(unit, false);
	STREAM_UpdateScenarioUnits();
}
