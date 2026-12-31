#pragma once
#include <cstdint>
#include <vector>
#include "cdcMath/Math.h"

namespace dtp { struct BulletMark; }
struct GlobalLoading;

// The holes that bullets leave in the level. Follows 0x772960 and 0x772EC0.
// Not like retail: that cuts the mark out of the faces that are drawn, here it is a flat square.
class BulletMarks {
public:
	static constexpr size_t most = 128; // then the oldest goes

	struct Mark {
		uint32_t picture; // in GlobalLoading::marks
		cdc::Vector center, normal;
		cdc::Vector across, along; // from the center to two sides
	};

	// What a surface gets, or null. Surfaces without an own entry get that of surface 0.
	static const dtp::BulletMark *Find(const dtp::BulletMark *kinds, uint32_t numKinds, uint32_t surface);
	// Both random numbers go from 0 to 1. False if the surface keeps no marks.
	bool Add(const dtp::BulletMark& kind, const cdc::Vector& at, const cdc::Vector& normal, float randomSize, float randomTurn);
	void Clear() { marks.clear(); }
	const std::vector<Mark>& All() const { return marks; }

private:
	std::vector<Mark> marks; // the oldest first
};

// Shows them, while a scene is recorded. False if a picture is missing. In BulletMarksDraw.cpp
bool MARKS_Draw(const BulletMarks& marks, const GlobalLoading& loading, const cdc::Vector& eyes);
