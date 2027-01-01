#pragma once
#include <cstdint>
#include "cdcMath/Math.h"

// The particles that objects start, for example the water of a tap. They follow the object and their emitters end
// with it. Instances and files are given by their ids, as both can be unloaded at any time.
void OBJECTPARTICLES_Start(uint32_t instance, uint32_t file, uint32_t index, int16_t marker); // file is a dtp::ParticleKinds
void OBJECTPARTICLES_EndEmitters(uint32_t instance, int16_t id);
void OBJECTPARTICLES_RemoveGroup(uint8_t group);
void OBJECTPARTICLES_Update(float seconds); // after the objects
void OBJECTPARTICLES_Draw(const cdc::Matrix& view, const cdc::Vector& eyes); // while a scene is recorded
void OBJECTPARTICLES_LeaveLevel(); // before its objects are released
