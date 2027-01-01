#pragma once
#include <cstdint>
#include <functional>
#include "cdcMath/Math.h"

namespace dtp { struct WeaponSettings; }

// When a person shoots, and where the bullets go. No engine dependencies. See docs/ENEMIES.md

// Shots come in bursts with pauses. 0x7978C0, 0x78D1E0
class BurstFire {
public:
	using Random = std::function<float()>; // from 0 to 1
	static constexpr uint32_t mostShots = 8; // in one call, so that a long frame is no salvo

	// How many shots are fired now. `row` is one of the settings' bursts, `may` is false if there is no target
	uint32_t Update(const dtp::WeaponSettings& settings, uint32_t row, bool may, float reloadSeconds, float seconds, const Random& random);
	bool IsFiring() const { return left > 0; } // within a burst
	uint32_t Loaded() const { return loaded; }

private:
	uint32_t left = 0, loaded = 0; // shots of this burst, rounds
	bool isLoaded = false; // for the first time
	float wait = 0.f; // until the next shot
};

// The largest distance that a person misses by at a distance of 1. The spread is a part of the way from the middle of a picture
// to its side, with the field of view of the global data in degrees. Divided by a number of the difficulty. 0x761AA0
float PersonSpread(const dtp::WeaponSettings& settings, float fieldOfView, float difficulty);

// From one point towards another one. `ring`, `within` and `angle` are from 0 to 1. `spread` is the largest distance
// from the middle after a way of 1
cdc::Vector ShotDirection(const dtp::WeaponSettings& settings, cdc::VectorArg from, cdc::VectorArg to, float spread, float ring, float within, float angle);

// Whether the way goes through an upright body, and after which part of it
bool ShotHitsBody(cdc::VectorArg from, cdc::VectorArg to, cdc::VectorArg feet, float height, float radius, float& fraction);
