#pragma once
#include <cstdint>
#include "cdc/dtp/objecttypes/uberobject.h"

// A part of an uber object that moves along a line, for example the cabin of an elevator. States tell
// it where to go with action 0x3A, and trigger 0x27 follows when it is there (0x70E7A0).
struct MotionPath {
	float from, to; // offsets along the axis
	float speed; // per second
	float acceleration, deceleration; // per second², it moves at full speed at once without them

	// That of the section, with what the level changes
	static MotionPath Make(const dtp::UberObjectProp::SectionProp& section, uint32_t index, uint32_t motion,
		const dtp::IntroDataUberObject *extra);
};

struct SectionMotion {
	enum Mode : uint32_t { AtStart = 0, AtEnd = 1, ToEnd = 2, ToStart = 3 };

	uint32_t mode = AtStart;
	float travelled = 0.f;
	float velocity = 0.f;

	void Set(uint32_t mode); // others are ignored
	bool IsMoving() const { return mode >= ToEnd; }
	bool Update(const MotionPath& path, float seconds); // true if it arrives
	float Offset(const MotionPath& path) const;
};
