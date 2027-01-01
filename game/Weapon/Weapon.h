#pragma once
#include <cstdint>

namespace dtp { struct WeaponSettings; }

// A weapon of the player: rounds, rate of fire, reloading and spread. This part knows only numbers,
// WeaponUpdate.h connects it to the game. See docs/WEAPONS.md for what is missing.
class Weapon {
public:
	enum Shot { Nothing, Fired, Empty };

	bool drawn = false;

	// Full if the level does not say how many rounds are in it. 0x74D150
	void Load(uint32_t rounds) { loaded = rounds; isLoaded = true; }
	bool IsLoaded() const { return isLoaded; } // whether the number is known

	// When it is pressed, and for automatic weapons as long as it is held
	Shot Trigger(const dtp::WeaponSettings& settings);
	bool Reload(const dtp::WeaponSettings& settings, uint32_t reserve, float seconds); // starts it, 0x750C10
	void Holster(); // gives up reloading
	void Wait(float seconds) { cooldown = cooldown > seconds ? cooldown : seconds; } // while it is taken out
	// Returns how many rounds went from the reserve into the weapon
	uint32_t Update(const dtp::WeaponSettings& settings, uint32_t reserve, float seconds);

	uint32_t Loaded() const { return loaded; }
	bool IsReloading() const { return reloadLeft > 0.f; }
	bool CanShoot() const { return !IsReloading() && cooldown <= 0.f; }
	float Spread(const dtp::WeaponSettings& settings) const; // widest, 1 = from the middle to the edge of the picture

	// How far from the middle a bullet goes, for two random numbers from 0 to 1. 0x761AA0
	static float SpreadOf(const dtp::WeaponSettings& settings, float spread, float ring, float within);

private:
	uint32_t loaded = 0; // 14
	bool isLoaded = false; // 16
	float heat = 0.f; // A0 of the weapon in the hands, 0 to 1
	float cooldown = 0.f;
	float late = 0.f; // how long ago it was over, within the last frame
	float reloadLeft = 0.f;
};

// Which part of a WeaponFireLoop is heard. The end begins only where the loop has a place for it.
class FireLoop {
public:
	enum Event { None, Begin, End };

	// `fired`: a shot in this frame, `goesOn`: the trigger is held and there are rounds
	Event Update(bool fired, bool goesOn, float seconds, float firstSwitch, float interval);
	bool IsRunning() const { return running; }
	void Stop() { running = false; }

private:
	bool running = false;
	float at = 0.f; // since it began
};
