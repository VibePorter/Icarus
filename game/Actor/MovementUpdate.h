#pragma once
#include <cstdint>
#include <vector>
#include "cdcMath/Math.h"

class Instance;
namespace cdc { struct NavObstacle; }

// People (family 53) who walk, turn and fall over

// Finds a way over the navigation mesh of a level and starts it. False, and says why, if they cannot
bool MOVEMENT_WalkTo(Instance *instance, cdc::VectorArg target, bool runs = false);
// The way on foot with both ends, without starting it. False if there is none
bool MOVEMENT_FindWay(cdc::VectorArg from, cdc::VectorArg to, std::vector<cdc::Vector>& path);
// Length of the way on foot, infinite if there is none
float MOVEMENT_Distance(cdc::VectorArg from, cdc::VectorArg to, bool throughObstacles = false);
// What stands in the way until it is removed, one for each object. Ways that were found before stay
void MOVEMENT_SetObstacle(uint32_t object, const cdc::NavObstacle& obstacle);
void MOVEMENT_RemoveObstacle(uint32_t object);
bool MOVEMENT_TurnTo(Instance *instance, cdc::VectorArg target); // on the spot
void MOVEMENT_Stop(Instance *instance);
bool MOVEMENT_IsFree(const Instance *instance); // could walk now: stands or walks, and is well
bool MOVEMENT_IsBusy(const Instance *instance);

void MOVEMENT_Fall(Instance *instance, bool knockedOut = false); // for good

// Once per frame, before the animations go on. The feet are those of the player, who is waited for
void MOVEMENT_Update(bool hasPlayer, cdc::VectorArg feet, float seconds);
