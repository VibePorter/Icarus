#pragma once
#include <cstdint>
#include <vector>
#include "cdcMath/Math.h"
#include "game/dtp/markup.h"

// Where somebody can take cover. No engine dependencies. See docs/COVER.md

// From GlobalPlayerInfo, 1 metre is 316.056
struct CoverTuning {
	float below = 94.817f, above = 107.465f; // 688 and 68C, how far the line may be below and above the feet
	float slope = 50.f; // 6B0, degrees
	float reach = 474.084f; // 6B4
	float angle = 145.f; // 6B8, degrees
	float memory = 0.3f; // 6BC, seconds for which the spot found last is preferred
	float nearEnd = 158.028f; // 6C0, closer to an end than that it goes to the end
	float middle = 126.422f; // 6C8, as wide is the part in the middle where the view chooses the end
	float wall = 126.422f; // 85C, distance to keep from the line
	float end = 126.422f; // 860, and from its ends
	float still = 3.16056f; // 864, half of it is too little to move
};

// A line along the foot of what covers. The free side is on the right, going along it
struct CoverLine {
	std::vector<cdc::Vector> points; // in the world
	cdc::Vector Normal(uint32_t segment) const; // level, to the free side. 0x675D40
};

// Puts the points into the world. False if the markup is for something else, or has no line. 0x614A40
bool COVER_Line(const dtp::Markup& markup, CoverLine& out);

// The nearest place to `point` between `a` and `b` that keeps `end` from both, then `offset` along `normal`.
// At the height of the point, or `onLine` at that of the line. `point` itself if that is `still`. 0x675590
cdc::Vector COVER_Place(cdc::VectorArg point, cdc::VectorArg a, cdc::VectorArg b, cdc::VectorArg normal, float end, float offset, bool onLine, float still);

struct CoverView {
	cdc::Vector feet, eyes, look; // the last one has any length
};

struct CoverSpot {
	int32_t line = -1, segment = -1;
	float score = -1.f, distance = 0.f;
	explicit operator bool() const { return line >= 0; }
};

// The best segment of a line for somebody, -1 if there is none. `last` was found there a moment ago, or -1. 0x6785F0
CoverSpot COVER_Rate(const CoverLine& line, const CoverView& view, int32_t last, const CoverTuning& tuning);

// Whether another part of the line is in the way from `from` to `to`, which is on `segment`. 0x678090
bool COVER_Sees(const CoverLine& line, int32_t segment, cdc::VectorArg from, cdc::VectorArg to, const CoverTuning& tuning);

// The best one of all. `last` counts if it is younger than `memory`. 0x679650
CoverSpot COVER_Find(const std::vector<CoverLine>& lines, const CoverView& view, const CoverSpot& last, const CoverTuning& tuning);
