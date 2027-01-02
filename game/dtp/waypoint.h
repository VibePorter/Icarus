#pragma once
#include <cstddef>
#include <cstdint>

namespace dtp {

struct NpcOccupations;
struct NpcAtAnchor;

// The routes of people in a level, ADMD 0x6C and 0x70. Serialized on x86, else cdcWorld/WaypointConvert.h fills them.
// What a person does at a node is read in 0x798020.
struct WaypointWait {
	uint32_t percent; // how likely, only the low byte
	float min, max; // seconds
};

struct WaypointLook {
	struct Point { float unknown0[12], position[4]; };
	uint32_t percent; // the same
	const Point *point; // 4
	float min, max; // 8
};

struct WaypointNode {
	enum Kind : uint8_t {
		Pass = 0, WaitForever = 1, Wait = 2, LookAt = 3, LookForever = 4,
		Notify = 5, // like 0, but something else is told. Not known more closely
		Here = 6, AtAnchor = 7, // an occupation
		Unknown8 = 8, // like 0, but nobody starts there (0x792240)
	};
	float axes[3][4]; // a person looks along the second one, 0x714E70
	float position[4]; // 30, 0x714E20
	int8_t unknown40;
	uint8_t kind; // 41
	uint16_t unknown42;
	union { // 44, by kind. Null for the others, except on x86
		const void *data;
		const WaypointWait *wait; // 2
		const WaypointLook *look; // 3, 4 (without times)
		const NpcOccupations *here; // 6
		const NpcAtAnchor *atAnchor; // 7
	};
	uint32_t barks; // 48, a pointer on x86. What they say there, 0x7924D0
	uint32_t movement; // 4C, 0 for the usual way to walk
};

struct WaypointSet {
	enum Mode : uint32_t { Loop = 0, OneWay = 1, BackAndForth = 2 };
	float matrix[4][4];
	uint32_t unknown40[4];
	uint32_t numNodes; // 50
	const WaypointNode *nodes; // 54
	uint32_t mode; // 58
	uint32_t unknown5C;
};

static_assert(sizeof(WaypointWait) == 0xC && offsetof(WaypointLook::Point, position) == 0x30);
static_assert(sizeof(void*) != 4 || (sizeof(WaypointLook) == 0x10 && sizeof(WaypointNode) == 0x50 && sizeof(WaypointSet) == 0x60 &&
	offsetof(WaypointNode, data) == 0x44 && offsetof(WaypointSet, mode) == 0x58));

}
