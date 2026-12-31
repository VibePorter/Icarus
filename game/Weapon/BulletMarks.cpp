#include <cmath>
#include "BulletMarks.h"
#include "game/dtp/weaponsettings.h"

using cdc::Vector;

const dtp::BulletMark *BulletMarks::Find(const dtp::BulletMark *kinds, uint32_t numKinds, uint32_t surface) {
	const dtp::BulletMark *other = nullptr;
	for (uint32_t i = 0; i < numKinds; i++) {
		if (kinds[i].surface == surface)
			return &kinds[i];
		if (!kinds[i].surface && !other)
			other = &kinds[i];
	}
	return other;
}

bool BulletMarks::Add(const dtp::BulletMark& kind, const Vector& at, const Vector& normal, float randomSize, float randomTurn) {
	if (kind.picture < 0 || !(kind.size > 0.f))
		return false;
	const float size = kind.size * (.5f + .5f * randomSize), angle = randomTurn * 6.2831853f;
	const float c = std::cos(angle) * size, s = std::sin(angle) * size;
	// Two directions within the surface: from the axis that it faces least
	const Vector& n = normal;
	const float x = std::fabs(n.x), y = std::fabs(n.y), z = std::fabs(n.z);
	Vector a = x <= y && x <= z ? Vector{0.f, n.z, -n.y, 0.f} : y <= z ? Vector{-n.z, 0.f, n.x, 0.f} : Vector{n.y, -n.x, 0.f, 0.f};
	const float length = std::sqrt(a.x * a.x + a.y * a.y + a.z * a.z);
	if (!(length > 0.f))
		return false;
	a = {a.x / length, a.y / length, a.z / length, 0.f};
	const Vector b {n.y * a.z - n.z * a.y, n.z * a.x - n.x * a.z, n.x * a.y - n.y * a.x, 0.f};
	if (marks.size() >= most)
		marks.erase(marks.begin());
	marks.push_back({uint32_t(kind.picture), at, n,
		{a.x * c + b.x * s, a.y * c + b.y * s, a.z * c + b.z * s, 0.f},
		{b.x * c - a.x * s, b.y * c - a.y * s, b.z * c - a.z * s, 0.f}});
	return true;
}
