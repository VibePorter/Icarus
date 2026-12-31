#pragma once
#include <functional>
#include "WeaponUpdate.h"

// ICARUS_WEAPON_SMOKE=1 with --scene: an automatic run that shoots at people through walls and without, at the
// body and the head, until the pistol is empty. Presses the real button of the mouse, except on Windows.
struct WeaponSmokeGame {
	std::function<void(const cdc::Vector& eyes, float yaw, float pitch)> look;
	std::function<void(bool down)> button;
};
enum class WeaponSmoke { Running, Passed, Failed };

WeaponSmoke WEAPON_SmokeUpdate(const WeaponView& view, const WeaponSmokeGame& game); // once per frame
