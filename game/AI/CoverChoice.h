#pragma once
#include <cstdint>
#include <functional>
#include <vector>
#include "cdcMath/Math.h"
#include "game/dtp/coverpoint.h"

// Which of the cover points of a level a person takes in a fight, and when they come out to shoot.
// No engine dependencies. See docs/COVER.md for what comes from retail.

// The threat is in front of the cover, at most 45 degrees to the side. 0x6E95C0
bool COVERPOINT_Faces(const dtp::CoverPoint& point, cdc::VectorArg threat);
// One can shoot there over the cover or at one of its sides. 0x6E9970
bool COVERPOINT_CanShoot(const dtp::CoverPoint& point, cdc::VectorArg threat);
// It is too low to hide somebody who stands
bool COVERPOINT_IsLow(const dtp::CoverPoint& point);
// Where the weapon is then, for a threat that it faces. False if there is no such place. 0x6E9A60
bool COVERPOINT_ShootFrom(const dtp::CoverPoint& point, cdc::VectorArg threat, cdc::Vector& place);
// Where somebody who comes from `self` stands behind it. 0x6E9010
cdc::Vector COVERPOINT_StandAt(const dtp::CoverPoint& point, cdc::VectorArg self, cdc::VectorArg threat);

// Whether one of the friends is in the way of shots from a place. `angle` is how far bullets go astray, in radians. 0x78C860
bool COVER_IsFriendBetween(cdc::VectorArg from, cdc::VectorArg threat, const std::vector<cdc::Vector>& friends, float angle);

struct CoverSearch {
	cdc::Vector self {}, threat {}; // both on the floor
	const dtp::CoverPoint *current = nullptr; // where they are now. Another one must not be further from the best distance
	float nearest = 0.f, farthest = 0.f; // from the threat
	float bandNear = 0.f, bandFar = 0.f; // the distances they like, the best one is in the middle
	float way = 0.f; // at most
	float keepAway = 0.f; // from the threat, on the way
	float spacing = 0.f; // between people
	std::vector<const dtp::CoverPoint*> taken;
	std::vector<const dtp::CoverPoint*> failed; // not to be tried again

	// A way on foot with both ends, false if there is none
	std::function<bool(cdc::VectorArg from, cdc::VectorArg to, std::vector<cdc::Vector>& path)> findWay;
	std::function<bool(cdc::VectorArg place)> isFriendBetween;
	// Whether nothing is in the way of a shot at the threat. Else what it hits
	std::function<bool(cdc::VectorArg from, cdc::Vector& hit)> isClear;
};

// The best of these, null if there is none. `current` if there is no better one. 0x6EA360
const dtp::CoverPoint *COVER_Choose(const CoverSearch& search, const std::vector<const dtp::CoverPoint*>& points);
// Whether they stay at `current` without looking for another one. 0x6EA1D0
bool COVER_IsStillGood(const CoverSearch& search);

// Hides and comes out to shoot. All of this is ours: retail has animations and goals for it
class CoverFight {
public:
	static constexpr float hide = 1.5f, hideLow = 2.5f; // seconds. The second one has the time to get down in it
	static constexpr float outAfterShot = 0.5f, outWithoutShot = 3.f;
	static constexpr int mostMisses = 2; // times out without a shot, then the place is no good
	enum class Step : uint8_t { None, Going, Hidden, GoingOut, Out };
	enum class Order : uint8_t { Nothing, GoOut, GoBack, GiveUp };

	void Take(float hides = hide) { *this = {}; step = Step::Going, hidden = hides; }
	void Leave() { *this = {}; }
	// `walks` is whether they are on their way or still standing up, `isThere` whether they are where they were sent,
	// `isFiring` whether a burst goes on
	Order Update(bool walks, bool isThere, bool isFiring, float seconds);
	Step Now() const { return step; }

private:
	Step step = Step::None;
	float time = 0.f; // in this step
	float hidden = hide;
	bool fired = false;
	int misses = 0;
};
