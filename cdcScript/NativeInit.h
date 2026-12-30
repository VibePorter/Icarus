#pragma once
#include <cstdint>

namespace cdc {

struct NativeActionInit {
	struct Action { const char *name; };
	Action *actionDtp;
};

// These two have the serialized layout on x86, where they are used in place
struct NativeMarkerInit {
	uint16_t type; // 0
	uint16_t pad; // 2
	uint32_t word4;
	enum : uint32_t { HOSTED = 1, ADDED = 2 };
	uint32_t kind; // 8
	const void *data; // C, the id of a hosted marker as uint32_t, or a NativeMarkerPlace
};

struct NativeMarkerPlace {
	int16_t segment; // 0, -1 for a place in the world
	uint16_t pad2;
	uint16_t id; // 4
	uint16_t pad6;
	float position[3]; // 8
	float rotation[3]; // 14, in degrees
};
static_assert(sizeof(NativeMarkerPlace) == 0x20);

struct NativeMusicInit {
	const char *name;
	uint32_t slotIndex;
};

}
