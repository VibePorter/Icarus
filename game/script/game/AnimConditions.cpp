#include "AnimConditions.h"
#include "cdc/dtp/animgraphcommon.h"
#include "cdcResource/ResolveSection.h"
#include "cdcResource/ScriptSection.h"
#include "cdcScript/NativeValues.h"
#include "cdcScript/Skipped.h"

using namespace cdc;

// Retail calls the script of the value with the actor (0x782B40, 0x7D3A70). The only one that is
// understood asks for the AI state (0x83EF90).
int AnimConditionOfActor(const dtp::TransitionCondition& condition) {
	auto *scripts = static_cast<ScriptSection*>(g_resolveSections[8]);
	if (condition.type == 0xB && condition.value && condition.value->type == 2 && condition.value->call &&
		scripts && condition.numArgs == 1 && condition.args && condition.args[0].data) {
		ScriptType *type = scripts->FindScript(condition.value->call[0]);
		if (type && FindNativeBase(type, "smartbool_actor_aistate_is"))
			return condition.args[0].data[4] == actorAiState;
	}
	reportSkipped<"a condition of an animation graph">();
	return -1;
}
