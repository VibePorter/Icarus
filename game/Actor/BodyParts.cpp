#include "BodyParts.h"
#include "game/dtp/objecttypes/globaldatabase.h"

bool BodyParts::Has(uint16_t part, uint32_t segment) const {
	for (const Range& range : ranges)
		if (range.part == part && int64_t(segment) >= range.first && int64_t(segment) <= range.last)
			return true;
	return false;
}

float BODY_DamageFactor(const BodyParts& body, const GlobalDatabase& global, uint32_t segment, uint32_t damageType) {
	float factor = 1.f;
	bool head = false;
	for (uint32_t i = 0; i < global.numBodyPartFactors; i++)
		if (body.Has(global.bodyPartFactors[i].part, segment)) {
			factor = global.bodyPartFactors[i].factor;
			head = global.bodyPartFactors[i].part == BodyParts::Head;
			break;
		}
	for (const BodyPartFactor& own : body.factors)
		if (body.Has(own.part, segment)) {
			factor += own.factor;
			head = own.part == BodyParts::Head;
		}
	if (head && damageType != HealthSystem::PlainKill) {
		if (body.headgear & 4)
			return body.headgear4.own ? body.headgear4.factor : global.headgear4Factor;
		if (body.headgear & 2)
			return body.headgear2.own ? body.headgear2.factor : global.headgear2Factor;
	}
	return factor;
}
