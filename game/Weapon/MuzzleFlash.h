#pragma once
#include <cstdint>

namespace cdc { struct Matrix; class Vector; }

// The flash of the pistol: its light and the short-lived particles of fx_pistol_muzzle_a. See docs/WEAPONS.md

constexpr float flashSeconds = 0.1f; // of the light, 3 frames of 1/30 s for the particles

void FLASH_Request(); // loads the shape of the light, that stays loaded
// While a scene is recorded. `pistol` is where its root is, `number` makes flashes differ. False if a part is missing.
bool FLASH_Draw(const cdc::Matrix& pistol, const cdc::Matrix& view, float seconds, uint32_t number);
void FLASH_Release(); // before a level or the renderer goes away
