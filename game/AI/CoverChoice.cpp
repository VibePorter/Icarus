#include <algorithm>
#include <cmath>
#include "CoverChoice.h"

using cdc::Vector;
using cdc::VectorArg;
using dtp::CoverPoint;

namespace {

constexpr float metre = 316.05f; // as in retail
constexpr float degrees = 57.2957795f;
constexpr uint32_t left = CoverPoint::Left | CoverPoint::LowLeft, right = CoverPoint::Right | CoverPoint::LowRight,
	over = CoverPoint::Over, anyWay = left | right | over;

Vector minus(VectorArg a, VectorArg b) { return {a.x - b.x, a.y - b.y, a.z - b.z, 0.f}; }
float dot(VectorArg a, VectorArg b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
float flatDot(VectorArg a, VectorArg b) { return a.x * b.x + a.y * b.y; }
float squared(VectorArg a) { return dot(a, a); }
Vector axis(const float (&v)[4]) { return {v[0], v[1], v[2], 0.f}; }
Vector placeOf(const CoverPoint& point) { return axis(point.position); }

// Of what is normalized in three dimensions, only x and y are compared. Zero without a direction. 0x4CF140
float flatCosine(VectorArg a, VectorArg b) {
	const float length = std::sqrt(squared(a) * squared(b));
	return length > 0.f ? flatDot(a, b) / length : 0.f;
}

// 0x6E8E10: between the way from there to the point and where it faces, in degrees. 180 is straight ahead of it
float angleFrom(const CoverPoint& point, VectorArg from) {
	const Vector way = minus(placeOf(point), from);
	const float length = std::hypot(way.x, way.y);
	return length < 0.1f * metre ? 0.f : std::acos(std::clamp(flatDot(way, axis(point.facing)) / length, -1.f, 1.f)) * degrees;
}

bool isBeside(float angle) { return angle > 45.f && angle < 160.f; }

float distanceToSegment(VectorArg point, VectorArg from, VectorArg to) {
	const Vector way = minus(to, from), there = minus(point, from);
	const float length = squared(way), t = length > 0.f ? std::clamp(dot(there, way) / length, 0.f, 1.f) : 0.f;
	return std::sqrt(squared(minus(there, {way.x * t, way.y * t, way.z * t, 0.f})));
}

float lengthOf(const std::vector<Vector>& path) {
	float length = 0.f;
	for (size_t i = 1; i < path.size(); i++)
		length += std::sqrt(squared(minus(path[i], path[i - 1])));
	return length;
}

struct Blocked { // what was in the way last, so that the next candidates behind it are left out without another search
	bool any = false;
	Vector at {};
};

// 0x6E9C90. Something close to the threat does not count, if the threat can walk around it
bool canHit(const CoverSearch& search, const CoverPoint& point, Blocked& blocked) {
	constexpr float around = 4.f * metre, same = 2.f * metre;
	Vector from, hit;
	if (!COVERPOINT_ShootFrom(point, search.threat, from))
		return false;
	if (search.isClear(from, hit))
		return true;
	if (squared(minus(hit, search.threat)) > around * around ||
		(blocked.any && squared(minus(hit, blocked.at)) <= same * same))
		return false;
	std::vector<Vector> path;
	if (search.findWay(hit, search.threat, path) && lengthOf(path) <= around)
		return true;
	blocked = {true, hit};
	return false;
}

bool isFree(const CoverSearch& search, const CoverPoint& point) { // 0x6E8D60
	return std::none_of(search.taken.begin(), search.taken.end(), [&](const CoverPoint *other) {
		return other == &point || squared(minus(placeOf(*other), placeOf(point))) < search.spacing * search.spacing;
	});
}

float fromBest(const CoverSearch& search, VectorArg place) {
	const float best = (search.bandFar - search.bandNear) * 0.5f + search.bandNear;
	return std::fabs(std::sqrt(squared(minus(place, search.threat))) - best);
}

}

bool COVERPOINT_Faces(const CoverPoint& point, VectorArg threat) {
	const Vector to = minus(threat, placeOf(point)), facing = axis(point.facing);
	return dot(facing, to) >= 0.f && !(flatDot(facing, to) / std::sqrt(squared(to)) < 0.707f); // also if it is right there
}

bool COVERPOINT_CanShoot(const CoverPoint& point, VectorArg threat) {
	const Vector to = minus(threat, placeOf(point));
	if (!(dot(axis(point.facing), to) >= 0.f))
		return false;
	if ((point.flags & over) || ((point.flags & left) && (point.flags & right)))
		return true;
	const float side = flatDot(axis(point.right), to); // 0x6E9700
	return ((point.flags & right) && side >= 0.f) || ((point.flags & left) && side <= 0.f);
}

bool COVERPOINT_IsLow(const CoverPoint& point) { return !(point.flags & (CoverPoint::Left | CoverPoint::Right)) || (point.flags & over); }

bool COVERPOINT_ShootFrom(const CoverPoint& point, VectorArg threat, Vector& place) {
	constexpr float aside = 208.593f, ahead = 189.63f, standing = 410.865f, crouched = 284.445f;
	const Vector to = minus(threat, placeOf(point)), r = axis(point.right), f = axis(point.facing), u = axis(point.up);
	const float x = dot(r, to), y = dot(f, to), z = dot(u, to);
	const bool atLeft = (point.flags & left) && x < 0.f, atRight = (point.flags & right) && x > 0.f;
	Vector local {0.f, 0.f, standing, 0.f};
	if (atLeft || atRight) {
		if (y == 0.f) // exactly at its side. Infinite in retail
			return false;
		if (!(point.flags & (CoverPoint::Left | CoverPoint::Right)))
			local.z = crouched;
		const float way = ahead / y;
		local = {(atLeft ? -aside : aside) + way * x, ahead, local.z + way * z, 0.f};
	} else if (!(point.flags & over)) {
		return false;
	}
	place = placeOf(point);
	for (int i = 0; i < 3; i++)
		place.vec128[i] += r.vec128[i] * local.x + f.vec128[i] * local.y + u.vec128[i] * local.z;
	return true;
}

Vector COVERPOINT_StandAt(const CoverPoint& point, VectorArg self, VectorArg threat) {
	const Vector middle = placeOf(point), r = axis(point.right);
	const auto aside = [&](float way) { return Vector {middle.x + r.x * way, middle.y + r.y * way, middle.z + r.z * way, 0.f}; };
	const Vector atLeft = aside(-0.5f * metre), atRight = aside(0.5f * metre);
	const bool isLeft = point.flags & left, isRight = point.flags & right, isOver = point.flags & over;
	if (!isLeft && !isRight)
		return middle;
	if (!isOver && isLeft != isRight)
		return isLeft ? atLeft : atRight;

	const float from = angleFrom(point, self), to = angleFrom(point, threat);
	const bool comesRight = flatDot(r, minus(self, middle)) >= 0.f;
	if (isOver) {
		const Vector way = minus(middle, self);
		if (from <= 45.f || std::hypot(way.x, way.y) < 0.2f * metre)
			return middle;
	}
	if (isBeside(to)) {
		const Vector way = minus(threat, middle);
		const bool isNear = flatDot(way, way) < 998.876f; // 0.1 m
		const bool goesRight = !isNear && flatDot(r, way) >= 0.f, isAhead = from >= 160.f;
		if (!goesRight && isLeft && (isAhead || (isBeside(from) && !comesRight)))
			return atLeft;
		if (goesRight && isRight && (isAhead || (isBeside(from) && comesRight)))
			return atRight;
	}
	return isOver ? middle : atLeft;
}

bool COVER_IsFriendBetween(VectorArg from, VectorArg threat, const std::vector<Vector>& friends, float angle) {
	const Vector start {from.x, from.y, from.z + metre, 0.f}, to = minus(threat, start);
	const float distance = squared(to);
	return std::any_of(friends.begin(), friends.end(), [&](VectorArg one) {
		const Vector way = minus({one.x, one.y, one.z + metre, 0.f}, start);
		const float there = squared(way), length = std::sqrt(there * distance);
		if (there > distance || !(length > 0.f))
			return false;
		const float cosine = dot(way, to) / length;
		return cosine >= 0.f && ((there < metre * metre && cosine > 0.5f) || std::acos(std::min(cosine, 1.f)) < angle);
	});
}

bool COVER_IsStillGood(const CoverSearch& search) {
	if (!search.current || !COVERPOINT_Faces(*search.current, search.threat) || !(search.current->flags & anyWay))
		return false;
	const Vector place = placeOf(*search.current);
	const float distance = squared(minus(place, search.threat)); // 0x78FA00
	Blocked blocked;
	return COVERPOINT_CanShoot(*search.current, search.threat) &&
		distance < search.bandFar * search.bandFar && distance > search.bandNear * search.bandNear &&
		!search.isFriendBetween(place) && canHit(search, *search.current, blocked);
}

const CoverPoint *COVER_Choose(const CoverSearch& search, const std::vector<const CoverPoint*>& points) {
	constexpr size_t most = 50;
	constexpr float fromPlayer = 3.f * metre, step = 2.f * metre, turnedBack = -0.342f;
	struct Candidate {
		const CoverPoint *point;
		float cost;
	};
	std::vector<Candidate> candidates;
	const float now = search.current ? fromBest(search, placeOf(*search.current)) : 0.f;
	for (const CoverPoint *point : points) {
		if (!point || point == search.current || (point->state & 1) || !(point->flags & CoverPoint::Usable) || !(point->flags & anyWay) ||
			std::count(search.failed.begin(), search.failed.end(), point))
			continue;
		const Vector place = placeOf(*point), way = minus(place, search.self);
		const float length = squared(way), distance = squared(minus(place, search.threat));
		if (!(length <= search.way * search.way && distance <= search.farthest * search.farthest &&
			distance >= search.nearest * search.nearest && distance >= fromPlayer * fromPlayer))
			continue;
		if (search.current && fromBest(search, place) > now)
			continue;
		if (COVERPOINT_Faces(*point, search.threat))
			candidates.push_back({point, length + (std::fabs(way.z) > step ? way.z * way.z : 0.f)});
	}
	std::stable_sort(candidates.begin(), candidates.end(), [](const Candidate& a, const Candidate& b) { return a.cost < b.cost; });
	candidates.resize(std::min(candidates.size(), most));

	Blocked blocked;
	bool onlyAway = false; // after a way that leads past the threat
	const float toThreat = squared(minus(search.threat, search.self));
	for (size_t i = 0; i < candidates.size(); i++) {
		const CoverPoint& point = *candidates[i].point;
		const Vector place = placeOf(point);
		if (!isFree(search, point) || !COVERPOINT_CanShoot(point, search.threat) ||
			flatCosine(minus(search.self, search.threat), minus(place, search.threat)) < turnedBack || // on the other side of it. 0x6E8C10
			search.isFriendBetween(place))
			continue;
		std::vector<Vector> path;
		if (!search.findWay(search.self, place, path))
			continue;
		if (search.keepAway > 0.f && search.keepAway * search.keepAway + metre < toThreat) { // 0x63A060
			bool isBad = lengthOf(path) > search.way;
			for (size_t k = 1; k < path.size(); k++)
				isBad = isBad || distanceToSegment(search.threat, path[k - 1], path[k]) < search.keepAway;
			if (isBad) {
				if (onlyAway)
					break;
				// From now on only what is behind them, seen from the threat. 0x6E8C90
				onlyAway = true;
				candidates.erase(candidates.begin() + i);
				std::erase_if(candidates, [&](const Candidate& other) {
					return flatCosine(minus(placeOf(*other.point), search.self), minus(search.threat, search.self)) >= turnedBack;
				});
				i = size_t(-1);
				continue;
			}
		}
		if (canHit(search, point, blocked))
			return &point;
	}
	return search.current && COVERPOINT_Faces(*search.current, search.threat) && COVERPOINT_CanShoot(*search.current, search.threat) &&
		!search.isFriendBetween(placeOf(*search.current)) && canHit(search, *search.current, blocked) ? search.current : nullptr;
}

CoverFight::Order CoverFight::Update(bool walks, bool isThere, bool isFiring, float seconds) {
	const auto next = [&](Step to) { step = to, time = 0.f, fired = false; };
	if (step == Step::None)
		return Order::Nothing;
	time += std::max(0.f, seconds);
	if (step == Step::Going || step == Step::GoingOut) {
		if (walks)
			return Order::Nothing;
		if (isThere) {
			next(step == Step::Going ? Step::Hidden : Step::Out);
			return Order::Nothing;
		}
		Leave(); // something stopped them
		return Order::GiveUp;
	}
	if (step == Step::Hidden) {
		if (time < hidden)
			return Order::Nothing;
		next(Step::GoingOut);
		return Order::GoOut;
	}
	if (isFiring) {
		fired = true;
		time = 0.f;
	}
	if (time < (fired ? outAfterShot : outWithoutShot))
		return Order::Nothing;
	misses = fired ? 0 : misses + 1;
	if (misses >= mostMisses) {
		Leave();
		return Order::GiveUp;
	}
	next(Step::Going);
	return Order::GoBack;
}
