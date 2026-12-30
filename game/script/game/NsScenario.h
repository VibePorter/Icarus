#pragma once
#include <cstdint>

namespace cdc { class ScriptManager; union DataValue; }

void RegisterScenarios(cdc::ScriptManager& manager);

// The method of scenarioref that returns the script object. Null if there is no such scenario.
void ScenarioRefGet(void *value, int32_t numArgs, cdc::DataValue *args, void *result);
