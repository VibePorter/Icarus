#pragma once
#include <cstdint>
#include <memory>
#include <unordered_map>
#include "cdcAnim/AnimGraphRun.h"

namespace cdc {

// The animation graph of an instance, and what the kinds of objects answer to it. The functions
// are named by the kind (family): 2 for sections of uber objects, 0x53 for people, 0x55 and 0x5A
// for simple objects with one or several animations.
class AnimGraphGame : public AnimGraphHost {
	const uint32_t family;
	std::unordered_map<int32_t, float> delays; // of 0x5A by the id of the transition, seconds

	void Delay(const dtp::ObjectBaseData& data, int32_t transition);
public:
	AnimAnswer section; // what a section plays, of the animations of its object
	AnimGraphChoice standing; // of people
	AnimAnswer walk; // of people, what they walk with
	bool walks = false; // whether they do now
	uint32_t crouchWeapon = 0; // of people, see Crouching
	std::shared_ptr<const Occupation> occupation; // of people, null without
	Place place = Place::Arrived; // for that, see OCCUPATION_Update
	AnimGraphRun run;

	AnimGraphGame(AnimComponentV2& component, const dtp::ObjectBaseData& data, uint32_t family);

	int Condition(const dtp::AnimStateGraph::Edge& edge, const dtp::TransitionCondition& condition, float seconds) override;
	void Taken(const dtp::AnimStateGraph::Edge& edge) override;
	bool Animation(uint32_t slot, AnimAnswer& answer) override;
	AnimGraphChoice Standing() override { return standing; }
	std::shared_ptr<const Occupation> Occupied(bool& otherSex) override;
	Place AtPlace() override { return place; }
	const Object *Loaded(uint32_t object) override;
	bool Walking(AnimAnswer& answer) override { answer = walk; return walks && walk.animation >= 0; }
	uint32_t Crouching() override { return crouchWeapon; }
};

}
