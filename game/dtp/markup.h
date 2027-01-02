#pragma once
#include <cstddef>
#include <cstdint>

namespace dtp {

// Lines that the makers of a level drew, ADMD 0x24 and 0x28. Serialized on x86, else cdcWorld/LevelConvert.cpp fills them.
struct Markup {
	// What a line is for, retail turns it into a flag (0x627C00). The others are not known
	enum Kind : uint8_t { Cover = 17 };
	struct Point { float position[3], direction[3]; }; // what the direction is for is not known
	float matrix[4][4]; // of the points
	uint32_t unknown40;
	uint16_t id, unknown46; // 44
	uint8_t kind; // 48
	uint8_t unknown49[3];
	uint32_t numPoints; // 4C
	const Point *points; // 50
};

static_assert(sizeof(Markup::Point) == 0x18 && offsetof(Markup, points) == 0x50);

}
