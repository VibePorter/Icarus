#include "LookAtPlayer.h"
#include "game/dtp/objecttypes/globaldatabase.h"

const dtp::LookAtRule *LookAtPlayer::Update(const GlobalDatabase& database, const dtp::NpcSettings& settings,
	float distance, bool sees, float seconds, uint32_t (*roll)())
{
	const bool wasNear = isNear;
	isNear = sees && distance <= settings.nearDistance && settings.chanceNear;
	if (!isNear) {
		rule = nullptr;
	} else if (!wasNear) {
		const uint32_t number = database.lookAtPlayerNear;
		if (roll() <= settings.chanceNear && database.lookAtRules && number < database.numLookAtRules &&
			roll() <= database.lookAtRules[number].chance)
		{
			rule = database.lookAtRules + number;
			left = rule->duration;
		}
	} else if (rule && left >= 0.f && (left -= seconds) < 0.f) {
		rule = nullptr;
	}
	return rule;
}
