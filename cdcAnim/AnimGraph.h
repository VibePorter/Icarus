#pragma once
#include <cstdint>

namespace dtp {
struct ObjectBaseData;
struct AnimEntry;
struct AnimLibrary;
struct NpcMovement;
struct TransitionCondition;
}

namespace cdc {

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

// The library of an object, null without. x86 does not check it.
const dtp::AnimLibrary *AnimGraph_Library(const dtp::ObjectBaseData& data);

}
