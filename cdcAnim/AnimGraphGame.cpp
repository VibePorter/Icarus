#include "AnimGraphGame.h"
#include "cdc/dtp/animgamedata.h"
#include "cdc/dtp/objectbasedata.h"
#include "cdcAnim/AnimComponentV2.h"
#include "cdcAnim/AnimStateGraph.h"
#include "cdcResource/CharacterData.h"
#include "cdcWorld/Instance.h"
#include "cdcWorld/Object.h"
#include "game/Actor/Occupations.h"
#include "game/script/game/AnimConditions.h"

namespace cdc {

AnimGraphGame::AnimGraphGame(AnimComponentV2& component, const dtp::ObjectBaseData& data, uint32_t family) :
	family(family), run(component, data, *this)
{
	run.character = family == 0x53;
	const dtp::AnimDelays *table = family == 0x5A ? AnimGraph_Delays(data) : nullptr;
	for (uint32_t i = 0; table && table->entries && i < table->count; i++) // 0x6E83D0
		Delay(data, table->entries[i].transition);
}

void AnimGraphGame::Delay(const dtp::ObjectBaseData& data, int32_t transition) {
	const dtp::AnimDelays *table = family == 0x5A ? AnimGraph_Delays(data) : nullptr;
	for (uint32_t i = 0; table && table->entries && i < table->count; i++) {
		const dtp::AnimDelay& delay = table->entries[i];
		if (delay.transition != transition)
			continue;
		if (delay.enabled)
			delays[transition] = delay.min + (delay.max - delay.min) * AnimGraphRun::Random();
		return;
	}
}

int AnimGraphGame::Condition(const dtp::AnimStateGraph::Edge& edge, const dtp::TransitionCondition& condition, float seconds) {
	if (family == 0x53 && condition.type == 0xB)
		return AnimConditionOfActor(condition);
	if (family == 0x5A && condition.type == 0xC) { // 0x6E86E0
		const auto delay = delays.find(int32_t(edge.id));
		return delay != delays.end() && seconds > delay->second;
	}
	AnimGraphRun::Report("a condition that the game does not answer is taken as false");
	return 0; // like in retail
}

void AnimGraphGame::Taken(const dtp::AnimStateGraph::Edge& edge) {
	if (family == 0x5A) // 0x6E8460. TODO: it also plays the sounds of the transition
		Delay(run.data, int32_t(edge.id));
}

std::shared_ptr<const Occupation> AnimGraphGame::Occupied(bool& otherSex) {
	const Object *object = run.component.instance->object;
	otherSex = object && object->character && object->character->otherSex;
	return occupation;
}

const Object *AnimGraphGame::Loaded(uint32_t object) { return OCCUPATION_Object(object); }

bool AnimGraphGame::Animation(uint32_t slot, AnimAnswer& answer) {
	if (family == 2 && slot == 0xB) { // 0x4EEE40
		answer = section;
		return true;
	}
	if (family == 0x55 && slot == 0xC) { // 0x6CF020
		const dtp::AnimIdle *idle = AnimGraph_Idle(run.data);
		if (!idle || !idle->animation)
			return false;
		answer = {*idle->animation, idle->list == 1};
		return true;
	}
	if (family == 0x53 && slot == 5 && standing.pose >= 0) { // 0x7440F0
		answer = {standing.pose, standing.poseList};
		return true;
	}
	if (family == 0x53 && (slot == 5 || slot == 0xA) && standing.animation >= 0) {
		answer = {standing.animation, standing.list};
		return true;
	}
	AnimGraphRun::Report("the game does not say what a dynamic fragment plays");
	return false;
}

}
