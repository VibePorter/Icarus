#pragma once
#include <cstdint>
#include <map>
#include "Patrol.h"

class Instance;

// People who walk the routes of their level: by themselves from the start, or because a script or a graph says so.
// Conversations, cinematics and seeing the player interrupt that. See docs/MOVEMENT.md
struct PatrolRoute { // a set of a loaded unit
	static constexpr uint16_t none = 0xFFFF;
	uint16_t unit = none, set = none;
	int32_t node = -1; // -1 for the nearest
};

// What a checkpoint keeps of a person
struct PatrolState {
	PatrolRoute routes[4]; // by PatrolSlot
	uint32_t active = 0;
	int32_t node = -1; // where they go or are
	int8_t direction = 1;
};

void PATROL_Assign(Instance *person, uint32_t slot, PatrolRoute route); // 0x6BAA60. Nothing happens if it has the set already
void PATROL_Update(float seconds); // once per frame, before MOVEMENT_Update
std::map<uint32_t, PatrolState> PATROL_Save(); // by id of the person
void PATROL_Restore(const std::map<uint32_t, PatrolState>& from);
