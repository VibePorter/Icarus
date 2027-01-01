#include <algorithm>
#include "CoverUpdate.h"
#include "cdc/dtp/admd.h"
#include "cdcWorld/CollisionWorld.h"
#include "cdcWorld/stream.h"
#include "cdcWorld/StreamUnit.h"

using namespace cdc;

// From the levels that are loaded now. The ids stay the same
static void gather(std::vector<CoverLine>& lines) {
	size_t used = 0;
	for (const StreamUnit& unit : StreamTracker) {
		const auto *admd = unit.used && unit.IsLoaded() && unit.level ? unit.level->admdData : nullptr;
		if (!admd || !admd->markups)
			continue;
		for (uint32_t i = 0; i < admd->numMarkups; i++) {
			if (used == lines.size())
				lines.emplace_back();
			if (!admd->markups[i] || !COVER_Line(*admd->markups[i], lines[used]))
				continue;
			lines[used++].id = uint32_t(unit.StreamUnitID) << 16 | (i & 0xFFFF);
		}
	}
	lines.resize(used);
}

// Nothing in front of the eyes of somebody who stands there. An assumption: retail has states of its animations for it
static bool isLow(VectorArg place, VectorArg normal) {
	constexpr float eyes = 568.9f; // GlobalPlayerInfo 0x678
	constexpr float depth = 2.f * 126.422f;
	const Vector from {place.x, place.y, place.z + eyes, 0.f};
	CollisionHit hit;
	return !COLLISION_Line(from, {from.x - normal.x * depth, from.y - normal.y * depth, from.z, 0.f}, {CollisionQuery::SIGHT}, hit);
}

void PlayerCover::Update(const PlayerCoverInput& input, float seconds) {
	if (!(seconds > 0.f))
		return;
	const Vector& feet = input.view.feet;
	if (!input.able) {
		stay.Leave();
		found = {};
		return;
	}
	gather(lines);
	if (stay.IsIn()) {
		found = {};
		if (input.holdToStay ? !input.held : input.pressed)
			stay.Leave();
		else if (stay.Update(lines, feet, seconds, tuning, place))
			low = isLow(place, stay.Run().normal);
		return;
	}

	age += seconds;
	CoverSpot last;
	if (found && age <= tuning.memory)
		for (size_t i = 0; i < lines.size(); i++)
			if (lines[i].id == foundLine) {
				last = found;
				last.line = int32_t(i);
			}
	found = COVER_Find(lines, input.view, last, tuning);
	if (!found)
		return;
	foundLine = lines[found.line].id;
	age = 0.f;
	CoverStay there; // only where there is room
	if (!there.Enter(lines, found, feet, tuning)) {
		found = {};
	} else if (input.pressed && there.Update(lines, feet, seconds, tuning, place)) {
		stay = there;
		low = isLow(place, stay.Run().normal);
		found = {};
	}
}
