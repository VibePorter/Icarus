#include <algorithm>
#include <cmath>
#include "CoverUpdate.h"
#include "cdc/dtp/admd.h"
#include "cdcCollide/Walk.h"
#include "cdcWorld/CollisionWorld.h"
#include "cdcWorld/Instance.h"
#include "cdcWorld/InstanceManager.h"
#include "cdcWorld/stream.h"
#include "cdcWorld/StreamUnit.h"
#include "game/DX3Player.h"
#include "game/dtp/physicsobject.h"

using namespace cdc;

// From the levels and objects that are loaded now. The ids stay the same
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
	// Crates and the like, which bring their own line
	for (const Instance *instance : InstanceManager::s_instances) {
		const auto *data = instance->objectFamilyId == dtp::PhysicsObject::Family ? static_cast<const dtp::PhysicsObject*>(instance->objectData) : nullptr;
		CollideShape box;
		if (!data || !data->isCover || !COLLISION_Box(*instance, box))
			continue;
		if (used == lines.size())
			lines.emplace_back();
		if (COVER_Around(box, lines[used]))
			lines[used++].id = 1u << 31 | uint32_t(instance->introUniqueID); // those of levels are smaller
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

// At the height of the waist. Retail moves a shape along (0x7B6620, 0x695230)
static bool isFree(VectorArg from, VectorArg to) {
	constexpr float waist = 158.025f;
	DX3Player *player = PlayerPair::s_pair ? PlayerPair::s_pair->getPlayer() : nullptr;
	const bool hasBody = player && player->instance;
	const uint32_t ignored[] {hasBody ? uint32_t(player->instance->introUniqueID) : 0};
	CollisionHit hit;
	return !COLLISION_Line({from.x, from.y, from.z + waist, 0.f}, {to.x, to.y, to.z + waist, 0.f}, {CollisionQuery::MOVEMENT, ignored, hasBody ? 1u : 0u}, hit);
}

void PlayerCover::Look(const PlayerCoverInput& input) {
	const CoverRun& run = stay.Run();
	const Vector& feet = input.view.feet;
	// Retail remembers which way the player is turned. At one end it is that one, else where they look
	const bool atRight = COVER_IsAtEnd(run, feet, true, tuning), atLeft = COVER_IsAtEnd(run, feet, false, tuning);
	const Vector way {-run.normal.y, run.normal.x, 0.f, 0.f};
	const bool right = atRight != atLeft ? atRight : input.view.look.x * way.x + input.view.look.y * way.y >= 0.f;
	corner = COVER_Corner(lines, run, input.view, right, tuning, isFree);
	swap = COVER_Swap(lines, run, input.view, right, tuning, isFree);
	if (corner && swap && corner.line == swap.line && corner.segment == swap.segment)
		(corner.gentle ? swap : corner) = {}; // 0x697C40

	// A gentle corner needs no key. 0x697960
	const Vector end = right ? run.right : run.left;
	const float left = ((end.x - feet.x) * way.x + (end.y - feet.y) * way.y) * (right ? 1.f : -1.f);
	if (corner.gentle && left <= tuning.end + tuning.still && (input.wish.x * way.x + input.wish.y * way.y) * (right ? 1.f : -1.f) > 0.5f)
		Go(corner, input);
}

void PlayerCover::Aim(const PlayerCoverInput& input, float seconds) {
	constexpr float longest = 1.f; // seconds to go back, if something is in the way
	const bool wasBeside = aim.Out() == CoverAim::Left || aim.Out() == CoverAim::Right;
	aim.Update(stay.Run(), {input.view.feet, input.view.look, low, input.crouched, input.aims, input.firePressed}, seconds, tuning, isFree);
	if (aim.Out() == CoverAim::Left || aim.Out() == CoverAim::Right) {
		place = aim.Place();
		returns = 0.f;
		return;
	}
	if (wasBeside)
		returns = longest;
	const float x = place.x - input.view.feet.x, y = place.y - input.view.feet.y;
	returns = x * x + y * y < 1.f ? 0.f : std::max(returns - seconds, 0.f);
}

void PlayerCover::Go(const CoverMove& to, const PlayerCoverInput& input) {
	travel.Begin(lines, to, input.view.feet, walkSpeed);
	if (travel.IsOn())
		stay.Leave();
	corner = swap = {};
	holds = -1.f;
}

void PlayerCover::Update(const PlayerCoverInput& input, float seconds) {
	if (!(seconds > 0.f))
		return;
	const Vector& feet = input.view.feet;
	if (!input.able) {
		Leave();
		holds = -1.f;
		found = {};
		return;
	}
	gather(lines);
	if (travel.IsOn()) {
		found = {};
		CoverSpot at;
		if (input.holdToStay ? !input.held : input.pressed) {
			travel.Stop();
		} else if (travel.Update(lines, feet, seconds, place, at) && at && stay.Enter(lines, at, feet, tuning)) {
			if (stay.Update(lines, feet, seconds, tuning, place))
				low = isLow(place, stay.Run().normal);
		}
		return;
	}
	if (stay.IsIn()) {
		found = {};
		if (input.holdToStay ? !input.held : input.pressed)
			Leave();
		else if (stay.Update(lines, feet, seconds, tuning, place))
			low = isLow(place, stay.Run().normal);
		corner = swap = {};
		if (stay.HasArrived())
			Aim(input, seconds);
		if (HasArrived() && !IsOut())
			Look(input);
		if (!stay.IsIn()) {
			holds = -1.f;
			return;
		}
		constexpr float isLong = 0.25f; // an assumption
		if (input.movePressed && (corner || swap))
			holds = 0.f;
		if (holds < 0.f)
			return;
		holds += seconds;
		if (corner && swap && input.moveHeld && holds < isLong)
			return;
		if (const CoverMove to = corner && (!swap || input.moveHeld) ? corner : swap)
			Go(to, input);
		holds = -1.f;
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
