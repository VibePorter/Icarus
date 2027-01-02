#pragma once
#include <cstdint>

namespace dtp {
struct ObjectBaseData;
struct AnimEntry;
struct AnimDelays;
struct AnimIdle;
struct AnimRandomSet;
struct AnimLibrary;
struct NpcMovement;
struct TransitionCondition;
}

namespace cdc {

struct BoneSet;
struct Object;

// Whether a condition holds, before it is negated, or -1 if it is not understood
using AnimConditionCheck = int (*)(const dtp::TransitionCondition&);

struct AnimGraphChoice {
	int32_t animation = -1; // -1 if the graph names none that is understood
	uint32_t list = 0; // 0 for the animations of the object, 1 for its library
	float speed = 1.0f;
	int32_t pose = -1; // of a standing character: the pose that `animation` moves, -1 without
	uint32_t poseList = 0;
};

// The animation that the graph of an object plays while nothing has happened to it: every state
// graph is in its first state, after passing transient ones, and no trigger was sent.
// What is not understood gives no animation, and is reported once.
// `standing` is what the walking of a character plays while it stands, if that is known.
AnimGraphChoice AnimGraph_Choose(const dtp::ObjectBaseData& data, AnimConditionCheck check, AnimGraphChoice standing = {});

// The movement data of an NPC, null without. Only for the data of NPCs, x86 does not check it.
const dtp::NpcMovement *AnimGraph_Movement(const dtp::ObjectBaseData& data);

// The animation that an NPC stands with in an AI state. It is assumed to hold no weapon
// and to have not moved.
AnimGraphChoice MovementStanding(const dtp::NpcMovement& movement, uint32_t aiState);

// One that they walk with, of the calm mode. `random` is from 0 to 1. None if there is no such animation
AnimGraphChoice MovementWalking(const dtp::NpcMovement& movement, uint32_t aiState, float random, bool runs = false);

// A bone set of an object, null for all bones: for number 0xFFFF and if the object has no such set. 0x45D980
const BoneSet *AnimGraph_BoneSet(const Object& object, uint16_t number);

// The library of an object, null without. x86 does not check it.
const dtp::AnimLibrary *AnimGraph_Library(const dtp::ObjectBaseData& data);

// Null without, or if the object is not of the family that has it
const dtp::AnimRandomSet *AnimGraph_RandomSet(const dtp::ObjectBaseData& data, uint32_t number);
const dtp::AnimDelays *AnimGraph_Delays(const dtp::ObjectBaseData& data);
const dtp::AnimIdle *AnimGraph_Idle(const dtp::ObjectBaseData& data);

}
