#pragma once
#include <cstdint>

namespace cdc { class ScriptManager; }

// The record of an actorsensor: whom it senses, and where, relative to its anchor. Plain numbers,
// so this is the serialized layout everywhere.
struct ActorSensorInit {
	enum Shape : int32_t { SPHERE, CONE, CYLINDER, HALF_CYLINDER, BEAM };

	uint8_t player; // 0
	uint8_t livingNpcs; // 1
	uint8_t bodies; // 2, dead or unconscious
	uint8_t enemiesOnly; // 3
	int32_t shape; // 4
	float range; // 8, the height for cylinders
	float radius; // C, an angle for cones
	float doorWidth; // 10, NPCs count when they are about to go through
	uint8_t bodiesInDoorway; // 14
	uint8_t vertical; // 15
	uint8_t pad16[2];
	uint8_t reportsEntering; // 18
	uint8_t reportsLeaving; // 19
	uint8_t once; // 1A, turned off by the first report
	uint8_t enabled; // 1B, at first
	uint8_t sensesCloaked; // 1C
	uint8_t byte1D;
	uint8_t pad1E[2];
};
static_assert(sizeof(ActorSensorInit) == 0x20);

void RegisterActorSensors(cdc::ScriptManager& manager);
