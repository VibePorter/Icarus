#pragma once
#include <cstdint>
#include "cdcMath/Math.h"

class Instance;

// Where something is, even while it moves. It does not keep the instance alive and finds it by its
// id. Like in retail the position is zero while there is no such instance.
struct Anchor {
	enum Kind { ORIGIN, SEGMENT, MARKER };
	uint32_t introUniqueID;
	Kind kind = ORIGIN;
	uint32_t number = 0; // of the segment or marker

	// As sounds and effects have it: 0 for the instance, above for a segment, below for a marker with that id.
	// The instance if it has no such marker
	static Anchor Of(Instance *instance, int16_t marker);

	cdc::Vector3 GetPosition() const;
	// Its rows 0 to 2 are the axes. The identity while there is no such instance.
	cdc::Matrix GetRotation() const;
};
