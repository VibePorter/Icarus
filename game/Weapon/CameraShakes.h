#pragma once
#include <vector>
#include "cdcMath/Math.h"

namespace dtp { struct CameraShake; }

// Moves the picture for a moment, from 0x771C50 and 0x772500. Several add up. Knows only numbers.
// Missing: turning the camera, waves, random amplitudes, fading in, repeating and fading with the distance.
// The shake of the pistol has none of these.
class CameraShakes {
public:
	static constexpr size_t most = 8; // more are not started

	// The data must stay loaded until Clear. False if it needs what is missing, or there are too many.
	bool Start(const dtp::CameraShake& shake);
	void Update(float seconds);
	void Clear() { active.clear(); }
	cdc::Vector Offset() const; // of the camera: to the right, down and forward

private:
	struct Active { const dtp::CameraShake *shake; float time; };
	std::vector<Active> active;
};
