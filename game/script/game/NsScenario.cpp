#include <cstring>
#include "NsScenario.h"
#include "cdcNative/game/NsScenario.h"
#include "cdcScript/NativeScriptType.h"
#include "cdcScript/NativeValues.h"
#include "cdcWorld/Scenario.h"

using namespace cdc;

static void returnBool(void *result, bool value) { *static_cast<uint8_t*>(result) = value; }

static Scenario *scenarioOf(void *self) {
	return static_cast<NsScenario*>(static_cast<ScriptObject*>(self))->m_scenario;
}

// Functions that the scripts of scenarios override
enum Event : uint32_t { STARTED = 5, STOPPED = 6 };

static void send(NsScenario *script, Event event) {
	if (Function *function = FindNativeFunction(script->GetType(), "scenario", event, 0))
		script->CallFunction(script->GetFunction(script->GetState(), function->prototype->vtIndex), 0, nullptr, nullptr);
}

static void preload(void *self, int32_t, DataValue*, void*) { // 0x4D6650
	if (Scenario *scenario = scenarioOf(self))
		scenario->Preload();
}

static void start(void *self, int32_t, DataValue*, void*) { // 0x4D6660
	Scenario *scenario = scenarioOf(self);
	if (scenario && scenario->Start())
		send(scenario->script.Get(), STARTED);
}

static void stop(Scenario *scenario, bool save) {
	if (scenario && scenario->Stop(save))
		send(scenario->script.Get(), STOPPED);
}

static void stop(void *self, int32_t, DataValue *args, void*) { stop(scenarioOf(self), args[0].int8Value); } // 0x4D6690

static void nothing(void*, int32_t, DataValue*, void*) {} // empty in retail as well

static void isActive(void *self, int32_t, DataValue*, void *result) { // 0x4D66C0
	const Scenario *scenario = scenarioOf(self);
	returnBool(result, scenario && scenario->active);
}

static void stopAll(void*, int32_t, DataValue *args, void*) { // 0x4E1B40
	const bool save = args[0].int8Value;
	for (size_t i = 0; i < SCENARIO_GetAll().size(); i++) {
		Scenario *scenario = SCENARIO_GetAll()[i];
		const auto *data = scenario->GetData();
		stop(scenario, save || (data && uint8_t(data->keepsState)));
	}
}

void ScenarioRefGet(void *value, int32_t, DataValue*, void *result) { // 0x4DF570
	uint32_t id;
	memcpy(&id, value, 4);
	Scenario *scenario = SCENARIO_Find(id);
	GCAssign<GCObject>(*static_cast<GCObject**>(result), scenario ? scenario->script.Get() : nullptr);
}

class NsScenario_ScriptType : public NativeScriptType {
public:
	NsScenario_ScriptType() : NativeScriptType("game/script/game/game", "scenario") {}

	bool InitType(ScriptType *type) override {
		NativeScriptType::InitType(type);
		InitFunction(0, preload);
		InitFunction(1, start);
		InitFunction(2, stop);
		InitFunction(3, nothing);
		InitFunction(4, isActive);
		return true;
	}

	ScriptObject *CreateObject(ScriptType *type) override { return new NsScenario(type); }
};

class NsScenarioManager_ScriptType : public NativeScriptType {
public:
	NsScenarioManager_ScriptType() : NativeScriptType("game/script/game/game", "scenariomanager") {}

	bool InitType(ScriptType *type) override {
		NativeScriptType::InitType(type);
		InitFunction(0, stopAll);
		return true;
	}

	ScriptObject *CreateObject(ScriptType *type) override { return new NsScenarioManager(type); }
};

void RegisterScenarios(ScriptManager& manager) {
	manager.RegisterNativeScriptType(new NsScenario_ScriptType());
	manager.RegisterNativeScriptType(new NsScenarioManager_ScriptType());
}
