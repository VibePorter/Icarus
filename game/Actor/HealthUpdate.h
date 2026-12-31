#pragma once
#include <cstdint>
#include "HealthSystem.h"

class Instance;
struct GameTracker;

// The health of the player or a person. Null for everything else, and if their object has no usable data
HealthSystem *HEALTH_Of(const Instance *instance);

void HEALTH_InitPlayer(Instance *instance, bool fresh); // keeps what he had if he comes from another level
void HEALTH_InitNpc(Instance *instance, GameTracker*); // of the family 53

// These also tell what follows from it
void HEALTH_Damage(Instance *instance, float amount, uint32_t type);
void HEALTH_Kill(Instance *instance, uint32_t type);
void HEALTH_Land(Instance *instance, float height);

void HEALTH_Update(float seconds); // once per frame, not while the game is paused
