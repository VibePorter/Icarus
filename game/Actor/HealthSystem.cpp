#include <algorithm>
#include "HealthSystem.h"

HealthDifficulty HealthSystem::difficulty {0.f, 1.f, 1.f, 1.f, 1.f, 1.f, 1.f, 0.f};
bool HealthSystem::isHardest = false;

namespace {

// x from 0 to 1 along the points
float along(const HealthData::Curve& curve, uint32_t count, float x) {
	if (!count)
		return 0.f;
	const float at = std::clamp(x, 0.f, 1.f) * float(count - 1);
	const uint32_t i = uint32_t(at);
	return i + 1 < count ? curve[i] + (curve[i + 1] - curve[i]) * (at - float(i)) : curve[count - 1];
}

float orOne(float divisor) { return divisor > 0.f ? divisor : 1.f; }

}

float HealthData::Resistance(const float *resistances, uint32_t type) {
	if (!resistances || type > 0x1C || type == 0xF || type == 0x1B)
		return 1.f;
	if (type == 0x12)
		return resistances[26];
	if (type == 0x1C)
		return resistances[25];
	return resistances[type - (type > 0xF) - (type > 0x12)];
}

void HealthSystem::Setup(const HealthData& from, bool player, float start, bool isInvulnerable, bool isImmortal) {
	data = from;
	isPlayer = player;
	invulnerable = data.invulnerable || isInvulnerable;
	immortal = data.immortal || isImmortal;
	Restore();
	if (start >= 0.f)
		stamina = health = start;
}

void HealthSystem::Restore() {
	stamina = health = data.max;
	extra = 0.f;
	regenDelay = data.regenDelay;
}

bool HealthSystem::KnocksOut(uint32_t type) const {
	return !isPlayer && (type == 7 || type == 0x11 || type == 0x12 || type == 0x1A);
}

float HealthSystem::LowFactor() const {
	const float below = data.max * data.toughPercent / 100.f;
	if (!data.toughWhenLow || health < 0.f || health > below || below <= 0.f)
		return 1.f;
	return 1.f - along(data.tough, data.numTough, health / below) * data.toughReduction / 100.f;
}

HealthSystem::Result HealthSystem::Lose() {
	extra = 0.f;
	health = immortal ? 0.1f : 0.f;
	return immortal ? Hurt : Died;
}

HealthSystem::Result HealthSystem::Damage(float amount, uint32_t type) {
	if (!IsSetUp() || invulnerable || IsDead())
		return Nothing;
	amount = amount * std::max(data.Resistance(type), 0.f) / orOne(isPlayer ? difficulty.player : difficulty.people);
	if (!(amount > 0.f)) // also not a number
		return Nothing;
	lastType = type;
	if (KnocksOut(type)) {
		if (IsUnconscious())
			return Nothing;
		stamina -= amount;
		return stamina <= 0.f ? KnockedOut : Hurt;
	}
	if (type == NoDamage1 || type == NoDamage2)
		return Nothing;
	regenDelay = data.regenDelay;
	if (extra >= amount) {
		extra -= amount;
	} else {
		health -= (amount - extra) * LowFactor();
		extra = 0.f;
	}
	return Total() > 0.f ? Hurt : Lose();
}

HealthSystem::Result HealthSystem::Kill(uint32_t type) {
	if (!IsSetUp() || invulnerable || IsDead())
		return Nothing;
	lastType = type;
	if (!KnocksOut(type))
		return Lose();
	if (IsUnconscious())
		return Nothing;
	stamina = 0.f;
	return KnockedOut;
}

void HealthSystem::Heal(float amount) {
	if (!IsSetUp() || IsDead() || !(amount > 0.f))
		return;
	health += amount;
	if (health >= data.max) { // all of it is added again, like retail
		health = data.max;
		extra = std::min(extra + amount, data.maxExtra);
	}
}

void HealthSystem::HealBase(float amount) {
	if (IsSetUp() && !IsDead() && amount > 0.f)
		health = std::min(health + amount, data.max);
}

HealthSystem::Result HealthSystem::Land(float height) {
	if (!IsSetUp() || !(height >= data.fallMin) || !(data.fallLethal > data.fallMin))
		return Nothing;
	const float amount = height >= data.fallLethal ? Total() + data.max :
		along(data.fall, data.numFall, (height - data.fallMin) / (data.fallLethal - data.fallMin)) * data.max;
	return amount > 1.f ? Damage(amount, Fall) : Nothing; // the first point of retail's curve is not a number
}

void HealthSystem::Update(float seconds) {
	if (!data.regenerates || !IsSetUp() || IsDead() || health >= data.max || data.regenTime <= 0.f)
		return;
	if (regenDelay > 0.f) {
		regenDelay -= isPlayer ? seconds / orOne(difficulty.regenDelay) : seconds;
		return;
	}
	health = std::min(health + data.max / data.regenTime * seconds * (isPlayer ? difficulty.regenAmount : 1.f), data.max);
}
