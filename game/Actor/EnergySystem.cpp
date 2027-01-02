#include <algorithm>
#include "EnergySystem.h"

void EnergySystem::Start(const EnergyValues& values) {
	Fill(values);
	sinceUse = values.delay;
}

bool EnergySystem::Use(float amount) {
	if (!(amount <= energy)) // also not a number
		return false;
	if (amount > 0.f) {
		energy -= amount;
		sinceUse = 0.f;
	}
	return true;
}

void EnergySystem::Add(float amount, const EnergyValues& values) {
	if (amount == amount) // ours. Less than nothing counts as well
		energy = std::min(energy + amount, values.Maximum());
}

uint32_t EnergySystem::FullCells(const EnergyValues& values) const {
	if (!(values.pointsPerCell > 0.f) || energy < values.pointsPerCell)
		return 0;
	const float least = values.hardest ? 0.f : 1.f;
	const float cells = float(double(energy) / values.pointsPerCell - 1e-4); // a full one is still in use
	return uint32_t(std::clamp(cells, least, 1e6f));
}

float EnergySystem::InCell(const EnergyValues& values) const {
	return energy - values.pointsPerCell * float(FullCells(values));
}

bool EnergySystem::IsCellLow(const EnergyValues& values) const {
	return values.pointsPerCell > 0.f && InCell(values) / values.pointsPerCell < 0.5f;
}

void EnergySystem::Update(float seconds, const EnergyValues& values) {
	if (!(seconds > 0.f))
		return;
	sinceUse += seconds;
	if (values.delay < sinceUse) {
		const float time = std::min(seconds, sinceUse - values.delay);
		Add(std::min(time * values.rate, values.pointsPerCell - InCell(values)), values);
	}
}
