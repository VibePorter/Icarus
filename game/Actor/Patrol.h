#pragma once
#include <cstdint>
#include <functional>
#include "cdcMath/Math.h"
#include "game/dtp/waypoint.h"

// The rules of routes that people walk, without the rest of the game. PatrolUpdate.h has the people

// Which route is meant, as scripts and graphs say it. Without one for the state they use the first
enum class PatrolSlot : uint32_t { Calm = 0, CalmedDown = 1, Alarmed = 2, AlarmedOther = 3 };

// The node after this one, or -1 if the route ends. `direction` is 1 at first and changes at the ends of a route
// that goes back and forth. `blocked` becomes true if a node was left out because nobody can get there. 0x78D3F0
int32_t PATROL_Next(const dtp::WaypointSet& set, int32_t node, int8_t& direction, bool& blocked, const std::function<bool(int32_t)>& canReach);
// Where somebody starts who has no first node, or -1. 0x714F60
int32_t PATROL_Nearest(const dtp::WaypointSet& set, cdc::VectorArg from);

cdc::Vector PATROL_Position(const dtp::WaypointSet& set, int32_t node); // 0x714E20
cdc::Vector PATROL_Facing(const dtp::WaypointSet& set, int32_t node); // 0x714E70

// What somebody does at a node before they go on. 0x798020
struct PatrolStop {
	enum What : uint8_t { Nothing, Stand, Look, Occupation } what = Nothing;
	bool forever = false;
	float seconds = 0.f; // not for occupations, which have their own
};
// `roll` is from 1 to 100, `random` from 0 to 1
PatrolStop PATROL_StopAt(const dtp::WaypointSet& set, int32_t node, bool blocked, uint32_t roll, float random);
