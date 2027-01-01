#pragma once
#include <cstdint>
#include <deque>
#include <vector>
#include "game/dtp/objecttypes/npcintro.h"
#include "game/dtp/waypoint.h"

namespace cdc {

struct SectionRecord;

// The routes of a level with native pointers. Nothing points into the payload.
struct NativeWaypoints {
	uintptr_t source = 0; // of the table in the payload
	std::vector<dtp::WaypointSet> sets;
	std::deque<std::vector<dtp::WaypointNode>> nodes;
	std::deque<dtp::WaypointWait> waits;
	std::deque<dtp::WaypointLook> looks;
	std::deque<dtp::WaypointLook::Point> points;
	std::deque<dtp::NpcAtAnchor> occupations; // the anchor is only used by those at one
	std::deque<std::vector<dtp::NpcOccupation>> entries;

	// The set that was at this address of the payload, null if there was none
	const dtp::WaypointSet *At(uintptr_t address) const;
};

// False if it is malformed
bool convertWaypoints(const SectionRecord& record, uintptr_t address, uint32_t count, NativeWaypoints& out);

}
