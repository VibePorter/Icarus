#include "WeaponMotion.h"

bool WeaponMotion::Update(const Lengths& lengths, bool drawn, bool fired, bool reloading, float seconds) {
	time += seconds;
	const bool away = kind == Hidden || kind == Holster;
	if (kind == Holster && time >= lengths.holster)
		Start(Hidden);
	if (!drawn) {
		if (!away)
			Start(Holster);
		return false;
	}
	if (away) {
		Start(Draw);
		return true;
	}
	if (fired)
		Start(Fire);
	else if (reloading != (kind == Reload))
		Start(reloading ? Reload : Idle);
	else if ((kind == Draw && time >= lengths.draw) || (kind == Fire && time >= lengths.fire))
		Start(Idle);
	return false;
}
