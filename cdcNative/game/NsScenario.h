#pragma once
#include "cdcNative/game/NsGameBase.h"
#include "cdcScript/ScriptManager.h"

class Scenario;

class NsScenario : public NsGameBase {
public:
	Scenario *m_scenario = nullptr; // 20, null once the scenarios are removed

	NsScenario(cdc::ScriptType *ty) : NsGameBase(ty) {}
	void OnSequences() override { cdc::ScriptManager::s_instance->AddActiveObject(this); }
};

class NsScenarioManager : public NsGameBase {
public:
	NsScenarioManager(cdc::ScriptType *ty) : NsGameBase(ty) {}
	void OnSequences() override { cdc::ScriptManager::s_instance->AddActiveObject(this); }
};
