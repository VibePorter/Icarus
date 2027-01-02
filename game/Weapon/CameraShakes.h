#pragma once
#include <vector>
#include "cdcMath/Math.h"
#include "game/dtp/camerashake.h"

// Moves the picture for a moment, from 0x771C50 and 0x772500. Several add up. Knows only numbers.
// Missing: changing the angle of the lens, waves, random amplitudes, fading in, repeating and fading with the distance.
// Those of the weapons and of the exploding door have none of these.
class CameraShakes {
public:
	static constexpr size_t most = 8; // more are not started

	// False if it needs what is missing, or there are too many.
	bool Start(const dtp::CameraShake& shake);
	void Update(float seconds);
	void Clear() { active.clear(); }
	struct Camera { cdc::Vector right, down, forward, eyes; }; // in the world
	void Move(Camera& camera) const; // 0x771F50

private:
	struct Active { dtp::CameraShake shake; float time; }; // a copy, as its file can be unloaded
	std::vector<Active> active;
};
