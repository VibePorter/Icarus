#pragma once
#include "Anchor.h"

class Instance;

namespace cdc {
class NativeScriptType;
class ScriptManager;
}

// Native values with resources of their own or that belong to the game: anchor, modelmarker, sound,
// cinematic, music and actorsensor.
void RegisterGameValues(cdc::ScriptManager& manager);

// The methods of `instance` that exist so far
void InitInstanceMethods(cdc::NativeScriptType& type);

// The same for others. The instance can be null
void SetInstanceVisible(Instance *instance, bool visible);
void RemoveInstance(Instance *instance); // at the end of the frame

// Lets the clocks of scripts go on. Once per frame.
void UpdateScriptClocks(float seconds);

// Lets sounds follow the anchors they play at. Once per frame, after the scripts.
void UpdateScriptSounds();

// Tell scripts who comes near their actor sensors and what is in their trigger volumes. Once per frame,
// after the scripts. The position is that of the player's feet, `player` can be null. The others went from
// their oldPosition to their position in `seconds`. Call the one for sensors first, the other sets oldPosition.
void UpdateScriptSensors(Instance *player, const cdc::Vector3& position, float seconds);
void UpdateTriggerVolumes(Instance *player, const cdc::Vector3& position);

// The value of a script with the type anchor. It is empty by default.
struct AnchorValue {
	Anchor *anchor;

	void Set(const Anchor *other) {
		Anchor *copy = other ? new Anchor(*other) : nullptr;
		delete anchor;
		anchor = copy;
	}
};
