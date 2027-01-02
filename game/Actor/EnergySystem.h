#pragma once
#include <cstdint>

// The energy of the player. This part knows only numbers, PlayerState.h connects it to the game.
// See docs/HEALTH.md.

struct EnergyValues { // from the augmentations and the difficulty
	float delay = 5.f; // seconds after use until it comes back
	float pointsPerCell = 50.f;
	uint32_t cells = 2;
	float rate = 3.f; // points per second
	bool hardest = false; // only the first cell fills up again then, otherwise two

	float Maximum() const { return float(cells) * pointsPerCell; } // 0x65E890
};

class EnergySystem { // at 278 of the player in retail
public:
	void Start(const EnergyValues& values); // 0x65EA70
	bool Use(float amount); // false if there is less than that. 0x65E8E0
	void Add(float amount, const EnergyValues& values); // 0x65E9B0
	void Fill(const EnergyValues& values) { energy = values.Maximum(); } // 0x65EA20
	void Lose(float amount) { if (amount > 0.f) energy = energy > amount ? energy - amount : 0.f; } // it goes on coming back. 0x65E780
	void Empty() { energy = sinceUse = 0.f; } // 0x65E990
	void Update(float seconds, const EnergyValues& values); // up to the end of a cell. 0x65EC50

	float Get() const { return energy; }
	uint32_t FullCells(const EnergyValues& values) const; // before the one in use. 0x65EAF0
	float InCell(const EnergyValues& values) const; // points in the one in use. 0x65EBB0
	bool IsCellLow(const EnergyValues& values) const; // 0x65EC10

private:
	float energy = 0.f; // 4
	float sinceUse = 0.f; // 8, seconds
};
