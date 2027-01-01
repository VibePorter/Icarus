#include <algorithm>
#include <cmath>
#include <type_traits>
#include "Weapon.h"
#include "game/dtp/weaponsettings.h"

Weapon::Shot Weapon::Trigger(const dtp::WeaponSettings& settings) {
	if (!drawn || !CanShoot())
		return Nothing;
	if (!loaded)
		return Empty;
	--loaded;
	cooldown = settings.interval - (late < settings.interval ? late : 0.f); // so that the rate does not depend on the frames
	late = 0.f;
	if (const float range = settings.spreadMax - settings.spreadMin; range > 0.f)
		heat = std::min(1.f, heat + settings.spreadShot / range);
	return Fired;
}

bool Weapon::Reload(const dtp::WeaponSettings& settings, uint32_t reserve, float seconds) {
	if (!drawn || !CanShoot() || !reserve || loaded >= settings.magazine || !(seconds > 0.f))
		return false;
	reloadLeft = seconds;
	return true;
}

void Weapon::Holster() {
	drawn = false;
	reloadLeft = 0.f;
}

uint32_t Weapon::Update(const dtp::WeaponSettings& settings, uint32_t reserve, float seconds) {
	late = cooldown > 0.f ? std::max(0.f, seconds - cooldown) : 0.f;
	cooldown = std::max(0.f, cooldown - seconds);
	if (const float range = settings.spreadMax - settings.spreadMin; range > 0.f)
		heat = std::max(0.f, heat - settings.spreadRecovery * seconds / range);
	if (!IsReloading() || (reloadLeft -= seconds) > 0.f)
		return 0;
	reloadLeft = 0.f;
	const uint32_t rounds = loaded < settings.magazine ? std::min(settings.magazine - loaded, reserve) : 0;
	loaded += rounds;
	return rounds;
}

float Weapon::Spread(const dtp::WeaponSettings& settings) const {
	return (settings.spreadMin + (settings.spreadMax - settings.spreadMin) * heat) * 0.01f;
}

float Weapon::SpreadOf(const dtp::WeaponSettings& settings, float spread, float ring, float within) {
	constexpr uint32_t numRings = std::extent_v<decltype(dtp::WeaponSettings::spreadRings)>;
	float sum = 0.f;
	for (float weight : settings.spreadRings)
		sum += weight;
	uint32_t i = 0;
	for (float left = ring * sum; i < numRings - 1 && (left -= settings.spreadRings[i]) > 0.f;)
		i++;
	return (float(i) + within) * spread / numRings;
}

FireLoop::Event FireLoop::Update(bool fired, bool goesOn, float seconds, float firstSwitch, float interval) {
	if (!running) {
		if (!fired)
			return None;
		running = true;
		at = 0.f;
		return Begin;
	}
	const float before = at;
	at += seconds;
	if (fired || goesOn || (interval > 0.f && std::floor((at - firstSwitch) / interval) == std::floor((before - firstSwitch) / interval)))
		return None;
	running = false;
	return End;
}
