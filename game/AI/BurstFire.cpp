#include <algorithm>
#include <cmath>
#include <iterator>
#include "BurstFire.h"
#include "game/Weapon/Weapon.h"
#include "game/dtp/weaponsettings.h"

using namespace cdc;

static uint32_t between(uint32_t min, uint32_t max, float random) { // both included, 0x601120
	return max <= min ? min : min + std::min(uint32_t(std::clamp(random, 0.f, 1.f) * float(max - min + 1)), max - min);
}

uint32_t BurstFire::Update(const dtp::WeaponSettings& settings, uint32_t row, bool may, float reloadSeconds, float seconds, const Random& random) {
	if (row >= std::min<size_t>(settings.numBursts, std::size(settings.bursts)) || !(settings.interval > 0.f) || !settings.magazine)
		return left = 0;
	const dtp::Burst& burst = settings.bursts[row];
	const auto pause = [&] { return std::max(0.f, burst.pauseMin + (burst.pauseMax - burst.pauseMin) * random()); };
	if (!isLoaded) {
		loaded = settings.magazine;
		isLoaded = true;
	}
	wait -= seconds;
	if (!may) {
		if (left)
			wait = std::max(wait, 0.f) + pause();
		left = 0;
		wait = std::max(wait, 0.f);
		return 0;
	}
	uint32_t shots = 0;
	while (wait <= 0.f) {
		if (shots == mostShots) {
			wait = 0.f;
			break;
		}
		if (!left && !(left = between(burst.shotsMin, burst.shotsMax, random())))
			return shots;
		shots++;
		left--;
		loaded--;
		wait += settings.interval;
		if (!loaded) {
			left = 0;
			loaded = settings.magazine;
			wait += std::max(0.f, reloadSeconds);
		} else if (!left)
			wait += pause();
	}
	return shots;
}

float PersonSpread(const dtp::WeaponSettings& settings, float fieldOfView, float difficulty) {
	if (!(fieldOfView > 0.f && fieldOfView < 180.f))
		return 0.f;
	return settings.spreadMin * 0.01f * std::tan(fieldOfView * 3.14159265f / 360.f) / (difficulty > 0.f ? difficulty : 1.f);
}

Vector ShotDirection(const dtp::WeaponSettings& settings, VectorArg from, VectorArg to, float spread, float ring, float within, float angle) {
	Vector f {to.x - from.x, to.y - from.y, to.z - from.z, 0.f};
	const float length = std::sqrt(f.x * f.x + f.y * f.y + f.z * f.z);
	if (!(length > 0.f))
		return Vector {0.f, -1.f, 0.f, 0.f};
	f = Vector {f.x / length, f.y / length, f.z / length, 0.f};
	const float flat = std::sqrt(f.x * f.x + f.y * f.y);
	const Vector r = flat > 1e-4f ? Vector {f.y / flat, -f.x / flat, 0.f, 0.f} : Vector {1.f, 0.f, 0.f, 0.f};
	const Vector u {r.y * f.z - r.z * f.y, r.z * f.x - r.x * f.z, r.x * f.y - r.y * f.x, 0.f};
	const float away = Weapon::SpreadOf(settings, spread, ring, within), turn = angle * 6.2831853f;
	const float x = away * std::cos(turn), y = away * std::sin(turn);
	const Vector d {f.x + r.x * x + u.x * y, f.y + r.y * x + u.y * y, f.z + r.z * x + u.z * y, 0.f};
	const float size = std::sqrt(d.x * d.x + d.y * d.y + d.z * d.z);
	return Vector {d.x / size, d.y / size, d.z / size, 0.f};
}

bool ShotHitsBody(VectorArg from, VectorArg to, VectorArg feet, float height, float radius, float& fraction) {
	const float dx = to.x - from.x, dy = to.y - from.y, dz = to.z - from.z, x = from.x - feet.x, y = from.y - feet.y;
	const float a = dx * dx + dy * dy, b = x * dx + y * dy, c = x * x + y * y - radius * radius;
	const float root = b * b - a * c;
	if (!(a > 0.f) || !(root >= 0.f))
		return false; // also straight up and down, which nobody shoots
	const float enters = std::max(0.f, (-b - std::sqrt(root)) / a), leaves = std::min(1.f, (-b + std::sqrt(root)) / a);
	if (enters > leaves)
		return false;
	const float z1 = from.z + dz * enters, z2 = from.z + dz * leaves;
	if (std::max(z1, z2) < feet.z || std::min(z1, z2) > feet.z + height)
		return false;
	fraction = enters;
	return true;
}
