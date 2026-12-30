#pragma once
#include <cstdint>
#include "cdcMath/Math.h"

class Instance;
struct GlobalDatabase;

namespace dtp {
struct LookAtRule;
struct NpcSettings;
}

// Whether a person looks at the player
class LookAtPlayer {
	bool isNear = false;
	const dtp::LookAtRule *rule = nullptr; // null if it does not look
	float left = -1.f; // seconds, negative for no end
public:
	// `sees`: the person can see the player, from any distance. `roll` gives numbers from 1 to 100.
	// The choice is made once each time the player comes near. 0x642990, 0x673C80
	const dtp::LookAtRule *Update(const GlobalDatabase& database, const dtp::NpcSettings& settings,
		float distance, bool sees, float seconds, uint32_t (*roll)());
};

// Tells the animations of everybody in the level. `feet` and `eyes` are those of the player, whose
// instance stays where it was made and may be null. Call before the animations are updated.
void UpdateLookAtPlayer(Instance *player, cdc::VectorArg feet, cdc::VectorArg eyes, float seconds);
