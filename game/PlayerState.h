#pragma once
#include <cstdint>
#include "game/Actor/EnergySystem.h"

// What goes on with the player besides their health: energy, and augmentations that are out of order

// Scripts can take the augmentations away for a while. Values of AugmentationSystem are replaced then
struct AugmentationFailure { // 130 of the player in retail
	bool active = false;
	float time = -1.f; // seconds left, negative without end
	bool showsEffect = false; // on the HUD, with a group of its own
	float effectTime = -1.f;
};

EnergyValues PLAYER_GetEnergyValues(); // for the augmentations and the difficulty of now
void PLAYER_Update(float seconds); // 0x78A0A0
void PLAYER_FailAugmentations(float seconds); // negative: until they are restored. 0x65C490, 0x65C550
void PLAYER_RestoreAugmentations(); // 0x65BAA0
void PLAYER_StartEffect(uint32_t effect); // of the global data of the player. 0x7895D0
void PLAYER_SetFailure(const AugmentationFailure& failure); // as it was at a checkpoint
