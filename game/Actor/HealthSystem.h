#pragma once
#include <array>
#include <cmath>
#include <cstdint>

// The health of the player and of people. This part knows only numbers, HealthUpdate.h connects it to the
// game. See docs/HEALTH.md for what is missing.

// What the object says about it, in its tune data at 2A0. Read by cdcResource/CharacterData.cpp.
struct HealthData {
	static constexpr uint32_t curvePoints = 16, numResistances = 27;
	using Curve = std::array<float, curvePoints>;

	bool toughWhenLow = false; // 0, bit 0
	bool regenerates = false; // 0, bit 1
	bool invulnerable = false; // 4, bit 0
	bool immortal = false; // 4, bit 1
	float max = 0.f; // 8. No health system without it
	float lowPercent = 0.f; // C
	float maxExtra = 0.f; // 14, above the maximum
	float toughPercent = 0.f; // 20, where that begins
	float toughReduction = 0.f; // 22, percent
	uint32_t numTough = 0; // 24
	Curve tough {}; // 28
	float regenDelay = 0.f; // 68, seconds after damage
	float regenTime = 0.f; // 6C, seconds from nothing to all
	float fallMin = 0.f, fallLethal = 0.f; // 70 and 74, heights
	uint32_t numFall = 0; // 78
	Curve fall {}; // 7C
	std::array<float, numResistances> resistances; // factors, from the base data of the object at 2C

	HealthData() { resistances.fill(1.f); }
	float Resistance(uint32_t type) const { return Resistance(resistances.data(), type); }
	static float Resistance(const float *table, uint32_t type); // 0x6E89D0, 1 without a table
};

// From the global data, for each of the three levels of difficulty
struct HealthDifficulty {
	float unknown0;
	float people; // 4, their damage is divided by it
	float player; // 8
	float regenDelay; // C, of the player
	float regenAmount; // 10
	float energyDelay; // 14, factors for the energy of the player
	float energyRate; // 18
	float unknown1C;
};

class HealthSystem { // vtable 0xAA621C, 0x66A110
public:
	enum DamageType : uint32_t { Fall = 0xB, NoDamage1 = 0x15, NoDamage2 = 0x16, PlainKill = 0x18 }; // of 0 to 1C
	enum Result { Nothing, Hurt, KnockedOut, Died };

	static HealthDifficulty difficulty; // the one that is chosen
	static bool isHardest; // whether that is the last one

	// `start` is what the level says, negative for all of it. 0x666560
	void Setup(const HealthData& data, bool isPlayer, float start = -1.f, bool invulnerable = false, bool immortal = false);
	bool IsSetUp() const { return data.max > 0.f; }

	Result Damage(float amount, uint32_t type); // 0x668890 and 0x667200
	Result Kill(uint32_t type); // 0x6679B0
	void Heal(float amount); // 0x667C70
	void HealBase(float amount); // without anything above the maximum. 0x666820
	Result Land(float height); // after a fall from there. 0x665E10
	void Update(float seconds); // 0x6694E0
	void Restore(); // like new, but not what scripts have set

	float Total() const { return extra > 0.f ? health + extra : health; } // 0x665C80
	float Base() const { return health; }
	float Extra() const { return extra; }
	float MaxExtra() const { return data.maxExtra; }
	float Fraction() const { return data.max > 0.f ? health / data.max : 0.f; }
	float Max() const { return data.max; }
	bool IsDead() const { return IsSetUp() && Total() <= 0.f; }
	bool IsUnconscious() const { return IsSetUp() && Total() > 0.f && stamina <= 0.f; } // 0x6663E0
	bool IsLow() const { return Total() < data.max * data.lowPercent / 100.f; } // 0x666B70

	bool invulnerable = false; // 88
	bool immortal = false; // 89
	uint32_t lastType = 0; // 3C, of the last damage

private:
	HealthData data;
	bool isPlayer = false;
	float stamina = 0.f; // 58, gone when knocked out
	float health = 0.f; // 5C
	float extra = 0.f; // 60
	float regenDelay = 0.f; // 64

	bool KnocksOut(uint32_t type) const; // 0x665B00
	float LowFactor() const; // 0x665D30
	Result Lose(); // when nothing is left
};

// How far somebody has fallen when he stands again, from the highest place on the way
class FallHeight {
	float top = 0.f;
	bool falling = false;
public:
	float Update(bool grounded, float z) { // 0x77F250
		if (!grounded) {
			top = falling ? std::fmax(top, z) : z;
			falling = true;
			return 0.f;
		}
		const float height = falling ? top - z : 0.f;
		falling = false;
		return height > 0.f ? height : 0.f;
	}
	float Now(float z) const { return falling && top > z ? top - z : 0.f; }
	void Reset() { falling = false; } // moved by something else
};
