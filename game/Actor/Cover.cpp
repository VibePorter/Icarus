#include <algorithm>
#include <cmath>
#include <utility>
#include "Cover.h"

using cdc::Vector;
using cdc::VectorArg;

namespace {

constexpr float radians = 0.0174532924f;

Vector minus(VectorArg a, VectorArg b) { return {a.x - b.x, a.y - b.y, a.z - b.z, 0.f}; }
float level(VectorArg a, VectorArg b) { return a.x * b.x + a.y * b.y; } // 0x7044F0
float length(VectorArg a) { return std::sqrt(level(a, a)); }

Vector direction(VectorArg a) { // level, 0x4CF0D0
	const float size = length(a);
	return size > 0.f ? Vector {a.x / size, a.y / size, 0.f, 0.f} : Vector {};
}

bool same(float a, float b) { return std::fabs(a - b) < 0.001f; } // 0x4945E0

}

Vector CoverLine::Normal(uint32_t segment) const {
	if (segment + 1 >= points.size())
		return {};
	const Vector way = direction(minus(points[segment + 1], points[segment]));
	return {way.y, -way.x, 0.f, 0.f};
}

bool COVER_Line(const dtp::Markup& markup, CoverLine& out) {
	out.points.clear();
	if (markup.kind != dtp::Markup::Cover || markup.numPoints < 2 || !markup.points)
		return false;
	const auto& m = markup.matrix;
	for (uint32_t i = 0; i < markup.numPoints; i++) {
		const float *p = markup.points[i].position;
		Vector to {};
		float *const at = &to.x;
		for (uint32_t k = 0; k < 3; k++)
			at[k] = p[0] * m[0][k] + p[1] * m[1][k] + p[2] * m[2][k] + m[3][k];
		if (!std::isfinite(to.x) || !std::isfinite(to.y) || !std::isfinite(to.z)) {
			out.points.clear();
			return false;
		}
		out.points.push_back(to);
	}
	// A mirrored line would have its free side on the left
	const float volume = m[0][0] * (m[1][1] * m[2][2] - m[1][2] * m[2][1]) + m[0][1] * (m[1][2] * m[2][0] - m[1][0] * m[2][2]) +
		m[0][2] * (m[1][0] * m[2][1] - m[1][1] * m[2][0]);
	if (volume < 0.f)
		std::reverse(out.points.begin(), out.points.end());
	return true;
}

bool COVER_Around(const cdc::CollideShape& box, CoverLine& out) {
	out.points.clear();
	uint32_t up = 2;
	for (uint32_t k = 0; k < 2; k++)
		if (std::fabs(box.axes[k].z) > std::fabs(box.axes[up].z))
			up = k;
	const Vector &a = box.axes[(up + 1) % 3], &b = box.axes[(up + 2) % 3], &c = box.axes[up];
	const float x = box.half[(up + 1) % 3], y = box.half[(up + 2) % 3], z = c.z > 0.f ? -box.half[up] : box.half[up];
	const float side = a.x * b.y - a.y * b.x < 0.f ? -1.f : 1.f; // against the clock, seen from above
	constexpr float corners[5][2] {{-1, -1}, {1, -1}, {1, 1}, {-1, 1}, {-1, -1}};
	for (const float (&corner)[2] : corners) {
		const float s = x * corner[0], t = y * corner[1] * side;
		const Vector at {box.center.x + a.x * s + b.x * t + c.x * z, box.center.y + a.y * s + b.y * t + c.y * z,
			box.center.z + a.z * s + b.z * t + c.z * z, 0.f};
		if (!std::isfinite(at.x + at.y + at.z)) {
			out.points.clear();
			return false;
		}
		out.points.push_back(at);
	}
	return true;
}

Vector COVER_Place(VectorArg point, VectorArg a, VectorArg b, VectorArg normal, float end, float offset, bool onLine, float still) {
	const Vector way = minus(b, a);
	const float size = length(way);
	float t = 0.f;
	if (size > 0.f) {
		const float margin = std::min(end, size * 0.5f) / size;
		t = std::clamp(level(minus(point, a), way) / (size * size), margin, 1.f - margin);
	}
	const Vector to {a.x + way.x * t + normal.x * offset, a.y + way.y * t + normal.y * offset,
		onLine ? a.z + way.z * t : point.z + normal.z * offset, 0.f};
	const Vector moved = minus(to, point);
	return level(moved, moved) + moved.z * moved.z < still * still * 0.25f ? Vector {point.x, point.y, point.z, 0.f} : to;
}

bool COVER_Sees(const CoverLine& line, int32_t segment, VectorArg from, VectorArg to, const CoverTuning& tuning) {
	constexpr float width = 31.605f, near = 6.321f;
	const auto& points = line.points;
	if (segment < 0 || size_t(segment) + 1 >= points.size())
		return false;
	// x to the right, y to the place
	const Vector ahead = direction(minus(to, from));
	const auto seen = [&](VectorArg at) {
		const Vector d = minus(at, from);
		return Vector {d.x * ahead.y - d.y * ahead.x, level(d, ahead), d.z, 0.f};
	};
	// Where it crosses the way
	const auto crosses = [](VectorArg a, VectorArg b) { return a.y - (b.y - a.y) / (b.x - a.x) * a.x; };
	const auto beside = [&](VectorArg a, VectorArg b) { return (a.x < -width && b.x < -width) || (a.x > width && b.x > width); };

	const Vector start = seen(points[segment]), stop = seen(points[segment + 1]);
	if (same(start.x, stop.x) || beside(start, stop))
		return false;
	const float distance = crosses(start, stop);
	if (distance < -near)
		return false;
	const float height = std::tan(tuning.slope * radians) * tuning.wall;
	for (size_t i = 0; i + 1 < points.size(); i++) {
		if (i == size_t(segment))
			continue;
		Vector a = seen(points[i]), b = seen(points[i + 1]);
		if ((a.z < -height && b.z < -height) || (a.z > height && b.z > height))
			continue;
		const auto cut = [](Vector& outside, VectorArg inside, float z) {
			const float part = (z - outside.z) / (inside.z - outside.z);
			outside = {outside.x + (inside.x - outside.x) * part, outside.y + (inside.y - outside.y) * part, z, 0.f};
		};
		if (a.z < -height)
			cut(a, b, -height);
		else if (b.z < -height)
			cut(b, a, -height);
		if (b.z > height)
			cut(b, a, height);
		else if (a.z > height)
			cut(a, b, height);
		if (beside(a, b) || same(a.x, b.x))
			continue;
		const float other = crosses(a, b);
		if (other < distance - near && other >= near)
			return false;
	}
	return true;
}

CoverSpot COVER_Rate(const CoverLine& line, const CoverView& view, int32_t last, const CoverTuning& tuning) {
	CoverSpot best;
	best.distance = 3.4028234e38f;
	const float limit = std::cos(tuning.angle * radians);
	const Vector look = direction(view.look), feet = view.feet;
	for (size_t i = 0; i + 1 < line.points.size(); i++) {
		const Vector a = line.points[i], b = line.points[i + 1], normal = line.Normal(uint32_t(i));
		if (level(minus(a, view.eyes), normal) > 0.f) // behind it
			continue;
		const float facing = -level(normal, look);
		if (!(facing >= limit))
			continue;
		const float distance = length(minus(COVER_Place(feet, a, b, {}, 0.f, 0.f, false, tuning.still), feet));
		if (!(distance <= tuning.reach))
			continue;

		// Near an end it goes there, otherwise straight to the line
		const Vector way = minus(b, a);
		const float size = length(way);
		const float t = size > 0.f ? std::clamp(level(minus(feet, a), way) / (size * size), 0.f, 1.f) : 0.f;
		const float toEnd = size * (t < 0.5f ? t : 1.f - t);
		Vector place = feet;
		if (toEnd <= tuning.nearEnd) {
			const bool second = size * 0.5f - toEnd <= tuning.middle * 0.5f ? level(way, look) > 0.f : t >= 0.5f;
			place = second ? b : a;
			place.z = feet.z;
		}
		place = COVER_Place(place, a, b, {}, tuning.end, 0.f, true, tuning.still);
		const float drop = feet.z - place.z;
		if (drop > tuning.below || drop < -tuning.above ||
			!COVER_Sees(line, int32_t(i), {view.eyes.x, view.eyes.y, place.z, 0.f}, place, tuning))
			continue;

		const Vector to = direction(minus(place, feet));
		float score = (level(to, look) + 1.f) * 0.5f * ((facing - limit) / (1.f - limit));
		if (level(to, normal) > -0.9f) { // not straight to it, so what is close to the line counts less
			constexpr float far = 252.84f;
			const float away = level(normal, minus(feet, a));
			if (away < far)
				score *= away / far;
		}
		if (int32_t(i) == last)
			score = 2.f;
		if (score > best.score || (std::fabs(score - best.score) < 1e-5f && distance < best.distance)) {
			best.line = 0;
			best.segment = int32_t(i);
			best.distance = distance;
			best.score = score;
		}
	}
	return best;
}

CoverSpot COVER_Find(const std::vector<CoverLine>& lines, const CoverView& view, const CoverSpot& last, const CoverTuning& tuning) {
	CoverSpot best;
	for (size_t i = 0; i < lines.size(); i++) {
		CoverSpot spot = COVER_Rate(lines[i], view, last.line == int32_t(i) ? last.segment : -1, tuning);
		if (!spot)
			continue;
		spot.line = int32_t(i);
		if (!best || (spot.score > best.score && (spot.score - best.score >= 0.001f || spot.distance <= best.distance)))
			best = spot;
	}
	return best;
}

float CoverRun::Width() const { return length(minus(right, left)); }

CoverRun COVER_Run(const std::vector<CoverLine>& lines, int32_t line, int32_t segment, VectorArg point, const CoverTuning& tuning) {
	const CoverLine& own = lines[line];
	const Vector a = own.points[segment], b = own.points[segment + 1];
	const Vector normal = own.Normal(uint32_t(segment)), way = direction(minus(b, a));
	const Vector origin = COVER_Place(point, a, b, {}, tuning.end, 0.f, true, 0.f);
	// x to the free side, y to the right
	const auto seen = [&](VectorArg at) {
		const Vector d = minus(at, origin);
		return Vector {level(d, normal), level(d, way), d.z, 0.f};
	};
	float left = seen(a).y, right = seen(b).y;
	const float turn = std::tan(tuning.straight * radians);

	struct Piece { Vector from, to; };
	std::vector<Piece> pieces;
	for (const CoverLine& other : lines)
		for (size_t i = 0; i + 1 < other.points.size(); i++) {
			if (&other == &own && i == size_t(segment))
				continue;
			const Piece piece {seen(other.points[i]), seen(other.points[i + 1])};
			if ((piece.from.z > tuning.below && piece.to.z > tuning.below) || (piece.from.z < -tuning.above && piece.to.z < -tuning.above))
				continue;
			pieces.push_back(piece);
		}
	for (bool grows = true; grows;) {
		grows = false;
		for (const Piece& p : pieces) {
			const float size = p.to.y - p.from.y;
			if (!(size > 0.001f) || std::fabs(p.to.x - p.from.x) > size * turn)
				continue;
			// How far aside it is where the run ends
			const auto meets = [&](float at) {
				const float y = std::clamp(at, p.from.y, p.to.y);
				const float x = p.from.x + (p.to.x - p.from.x) * (y - p.from.y) / size;
				return x * x + (y - at) * (y - at) < tuning.join * tuning.join;
			};
			if (p.from.y < left && meets(left)) {
				left = p.from.y;
				grows = true;
			}
			if (p.to.y > right && meets(right)) {
				right = p.to.y;
				grows = true;
			}
		}
	}
	for (const Piece& p : pieces) { // in front of the wall, as deep as two bodies
		const float deep = tuning.wall * 2.f;
		if (std::max(p.from.x, p.to.x) < tuning.join || std::min(p.from.x, p.to.x) > deep)
			continue;
		float y0 = p.from.y, y1 = p.to.y;
		if (const float across = p.to.x - p.from.x; std::fabs(across) > 0.001f) {
			const auto at = [&](float x) { return p.from.y + (p.to.y - p.from.y) * std::clamp((x - p.from.x) / across, 0.f, 1.f); };
			y0 = at(0.f), y1 = at(deep);
		}
		if (y0 > y1)
			std::swap(y0, y1);
		if (y0 >= 0.f) {
			right = std::min(right, y0);
		} else if (y1 <= 0.f) {
			left = std::max(left, y1);
		} else {
			left = right = 0.f;
			break;
		}
	}
	const float rise = length(minus(b, a)) > 0.f ? (b.z - a.z) / length(minus(b, a)) : 0.f;
	const auto on = [&](float y) { return Vector {origin.x + way.x * y, origin.y + way.y * y, origin.z + rise * y, 0.f}; };
	return {on(left), on(right), normal};
}

bool CoverStay::Enter(const std::vector<CoverLine>& lines, const CoverSpot& spot, VectorArg feet, const CoverTuning& tuning) {
	if (!spot || size_t(spot.line) >= lines.size() || spot.segment < 0 || size_t(spot.segment) + 1 >= lines[spot.line].points.size())
		return false;
	const CoverRun there = COVER_Run(lines, spot.line, spot.segment, feet, tuning);
	if (!(there.Width() >= tuning.bodyWidth - tuning.slack)) // 0x691FD0
		return false;
	in = true;
	arrived = false;
	line = lines[spot.line].id;
	segment = spot.segment;
	seconds = 0.f;
	run = there;
	return true;
}

Vector CoverStay::Along(VectorArg to) const {
	const Vector way {-run.normal.y, run.normal.x, 0.f, 0.f};
	const float part = level(to, way);
	return {way.x * part, way.y * part, 0.f, 0.f};
}

bool CoverStay::IsNear(VectorArg a, VectorArg b, VectorArg feet, const CoverTuning& tuning) const {
	const Vector on = COVER_Place(feet, a, b, {}, 0.f, 0.f, true, 0.f), d = minus(feet, on);
	const float away = level(d, run.normal), aside = level(d, {-run.normal.y, run.normal.x, 0.f, 0.f});
	return d.z <= tuning.below && d.z >= -tuning.above && away >= tuning.closest && away <= tuning.farthest && std::fabs(aside) <= tuning.farthest;
}

bool CoverStay::Update(const std::vector<CoverLine>& lines, VectorArg feet, float passed, const CoverTuning& tuning, Vector& place) {
	constexpr float longest = 1.5f; // seconds on the way there, an assumption
	if (!in)
		return false;
	in = false;
	const auto at = std::find_if(lines.begin(), lines.end(), [&](const CoverLine& l) { return l.id == line; });
	if (at == lines.end() || size_t(segment) + 1 >= at->points.size())
		return false;
	const auto share = [&](VectorArg a, VectorArg b) {
		const Vector way = minus(b, a);
		const float square = level(way, way);
		return square > 0.f ? level(minus(feet, a), way) / square : 0.f;
	};
	auto here = at;
	// Onto the next segment, where the run goes on. 0x67BEE0
	if (const float t = share(at->points[segment], at->points[segment + 1]); t < 0.f || t > 1.f) {
		const float turn = std::cos(tuning.straight * radians);
		const Vector before = at->Normal(uint32_t(segment));
		bool found = false;
		for (auto other = lines.begin(); !found && other != lines.end(); ++other)
			for (size_t i = 0; !found && i + 1 < other->points.size(); i++) {
				const Vector a = other->points[i], b = other->points[i + 1];
				const float s = share(a, b);
				if (!(s >= 0.f && s <= 1.f) || level(other->Normal(uint32_t(i)), before) < turn || !IsNear(a, b, feet, tuning))
					continue;
				found = true;
				here = other;
				line = other->id;
				segment = int32_t(i);
			}
	}
	run = COVER_Run(lines, int32_t(here - lines.begin()), segment, feet, tuning);
	if (!(run.Width() >= tuning.bodyWidth - tuning.slack))
		return false;
	place = COVER_Place(feet, run.left, run.right, run.normal, tuning.end, tuning.wall, false, 0.f);
	if (const Vector left = minus(place, feet); !arrived && level(left, left) < 1.f)
		arrived = true;
	seconds += passed;
	if (arrived ? !IsNear(here->points[segment], here->points[segment + 1], feet, tuning) : !(seconds < longest))
		return false;
	return in = true;
}

bool COVER_IsAtEnd(const CoverRun& run, VectorArg feet, bool right, const CoverTuning& tuning) {
	const Vector way {-run.normal.y, run.normal.x, 0.f, 0.f};
	return (right ? level(minus(run.right, feet), way) : level(minus(feet, run.left), way)) <= tuning.end + tuning.lean;
}

namespace {

struct Candidate {
	CoverMove move;
	CoverRun run;
};

// The best one with room for somebody and a free way
CoverMove choose(std::vector<Candidate>& all, VectorArg feet, const CoverIsFree& isFree) {
	std::stable_sort(all.begin(), all.end(), [](const Candidate& a, const Candidate& b) { return a.move.score > b.move.score; });
	for (const Candidate& c : all) {
		Vector from = feet;
		bool isGood = true;
		for (uint32_t i = 0; isGood && i < c.move.numPlaces; i++) {
			isGood = !isFree || isFree(from, c.move.places[i]);
			from = c.move.places[i];
		}
		if (isGood)
			return c.move;
	}
	return {};
}

// A segment as seen from the end of a run: x to the free side, y in the direction in which one goes
struct Ahead {
	Vector origin, normal, way;
	Vector operator()(VectorArg at) const {
		const Vector d = minus(at, origin);
		return {level(d, normal), level(d, way), d.z, 0.f};
	}
};

// The run itself, and what lies behind it in the same line
bool isPart(VectorArg a, VectorArg b, const CoverTuning& tuning) {
	return std::fabs(a.x) < tuning.join && std::fabs(b.x) < tuning.join && std::max(a.y, b.y) < tuning.join;
}

bool isLevel(VectorArg a, VectorArg b, const CoverTuning& tuning) {
	return (a.z <= tuning.below || b.z <= tuning.below) && (a.z >= -tuning.above || b.z >= -tuning.above);
}

bool hasRoom(const CoverRun& run, const CoverTuning& tuning) { return run.Width() >= tuning.bodyWidth - tuning.slack; }

}

CoverMove COVER_Corner(const std::vector<CoverLine>& lines, const CoverRun& run, const CoverView& view, bool right,
	const CoverTuning& tuning, const CoverIsFree& isFree) {
	constexpr float sharpest = 2.79252672f, half = 1.57079637f; // 160 and 90 degrees
	const float side = right ? 1.f : -1.f, reach = tuning.wall * 4.f;
	const Vector end = right ? run.right : run.left, feet = view.feet;
	const Ahead seen {end, run.normal, {-run.normal.y * side, run.normal.x * side, 0.f, 0.f}};
	const float own = seen(feet).y;
	std::vector<Candidate> all;
	for (size_t l = 0; l < lines.size(); l++)
		for (size_t i = 0; i + 1 < lines[l].points.size(); i++) {
			const Vector first = lines[l].points[i], second = lines[l].points[i + 1], a = seen(first), b = seen(second);
			if (isPart(a, b, tuning) || !isLevel(a, b, tuning) || std::max(a.y, b.y) < own + tuning.join)
				continue;
			const Vector nearest = COVER_Place(end, first, second, {}, 0.f, 0.f, true, 0.f);
			const float apart = length(minus(nearest, end));
			const Vector normal = lines[l].Normal(uint32_t(i));
			const float turn = std::acos(std::clamp(level(normal, run.normal), -1.f, 1.f));
			if (!(apart <= reach) || !(turn <= sharpest) || length(normal) == 0.f)
				continue;

			Candidate c;
			const Vector corner {end.x + run.normal.x * tuning.wall, end.y + run.normal.y * tuning.wall, end.z, 0.f};
			c.run = COVER_Run(lines, int32_t(l), int32_t(i), corner, tuning);
			if (!hasRoom(c.run, tuning))
				continue;
			const auto stand = [&](VectorArg at) { return COVER_Place(at, c.run.left, c.run.right, normal, tuning.end, tuning.wall, true, 0.f); };
			Vector place = stand(right ? c.run.right : c.run.left);
			if (c.run.Width() >= tuning.narrow + tuning.slack || !(length(minus(place, feet)) < reach)) {
				place = stand(feet);
				if (level(minus(place, feet), run.normal) < -tuning.slack) // round the outside
					place = stand(corner);
			}
			const Vector way = minus(place, feet);
			if (!(length(way) <= reach))
				continue;
			// Not for what is behind the player
			const Vector at = COVER_Place(feet, c.run.left, c.run.right, {}, tuning.end, 0.f, true, 0.f);
			const float facing = level(direction(minus(at, feet)), direction(view.look));
			if (facing < -0.5f)
				continue;
			const float sharp = turn < half ? turn / half * 0.5f + 0.5f : (sharpest - turn) / (sharpest - half);
			c.move.score = std::max(((reach - length(way)) / reach + sharp) * 0.5f * ((facing + 1.f) * 0.5f), 0.001f);
			c.move.line = int32_t(l);
			c.move.segment = int32_t(i);
			c.move.gentle = std::fabs(std::cos(turn)) >= 0.70710678f && apart <= tuning.end + tuning.still;
			if (level(normal, seen.way) > 0.f && turn > tuning.straight * radians) { // wide enough round the outside
				const float out = tuning.wall * std::min(1.f, std::tan(turn * 0.5f));
				const Vector back = minus(nearest, place), along = direction({-normal.y, normal.x, 0.f, 0.f});
				const float sign = level(back, along) < 0.f ? -out : out;
				c.move.places[0] = {corner.x + seen.way.x * out, corner.y + seen.way.y * out, feet.z, 0.f};
				c.move.places[1] = {nearest.x + normal.x * tuning.wall + along.x * sign, nearest.y + normal.y * tuning.wall + along.y * sign, feet.z, 0.f};
				c.move.numPlaces = 2;
			}
			c.move.places[c.move.numPlaces++] = place;
			all.push_back(c);
		}
	return choose(all, feet, isFree);
}

CoverMove COVER_Swap(const std::vector<CoverLine>& lines, const CoverRun& run, const CoverView& view, bool right,
	const CoverTuning& tuning, const CoverIsFree& isFree) {
	const float side = right ? 1.f : -1.f, reach = tuning.swapReach + tuning.slack;
	const Vector feet = view.feet, way {-run.normal.y * side, run.normal.x * side, 0.f, 0.f};
	// Not for somebody who looks back along the cover, or far away from it. 0x697C40
	const Vector look = direction(view.look);
	const float angle = std::atan2(level(look, way), -level(look, run.normal)) / radians;
	if (!COVER_IsAtEnd(run, feet, right, tuning) || !(angle >= -30.f && angle <= 100.f))
		return {};
	const Vector on = COVER_Place(feet, run.left, run.right, {}, tuning.end, 0.f, true, 0.f);
	const Vector from {on.x + way.x * tuning.end, on.y + way.y * tuning.end, on.z, 0.f};
	const Ahead seen {right ? run.right : run.left, run.normal, way};
	std::vector<Candidate> all;
	for (size_t l = 0; l < lines.size(); l++)
		for (size_t i = 0; i + 1 < lines[l].points.size(); i++) {
			const Vector first = lines[l].points[i], second = lines[l].points[i + 1], a = seen(first), b = seen(second);
			const Vector normal = lines[l].Normal(uint32_t(i));
			if (isPart(a, b, tuning) || !isLevel(a, b, tuning) ||
				level(normal, run.normal) < std::cos((tuning.swapTurn + 0.1f) * radians))
				continue;
			const Vector to = minus(COVER_Place(from, first, second, {}, 0.f, 0.f, true, 0.f), from);
			const float distance = length(to);
			if (!(distance <= reach))
				continue;
			const float aside = distance > 0.f ? std::fabs(std::atan2(level(to, run.normal), level(to, way))) / radians : 0.f;
			if (!(aside <= tuning.swapAngle + 0.1f))
				continue;
			Candidate c;
			c.run = COVER_Run(lines, int32_t(l), int32_t(i), from, tuning);
			if (!hasRoom(c.run, tuning))
				continue;
			c.move.line = int32_t(l);
			c.move.segment = int32_t(i);
			c.move.score = std::max(std::clamp((tuning.swapAngle - aside) / tuning.swapAngle, 0.f, 1.f) * 0.2f + (reach - distance) / reach * 0.8f, 0.001f);
			c.move.places[c.move.numPlaces++] = COVER_Place(from, c.run.left, c.run.right, normal, tuning.end, tuning.wall, true, 0.f);
			all.push_back(c);
		}
	return choose(all, feet, isFree);
}

void CoverTravel::Begin(const std::vector<CoverLine>& lines, const CoverMove& to, VectorArg feet, float speed) {
	on = to && size_t(to.line) < lines.size() && to.numPlaces && speed > 0.f;
	if (!on)
		return;
	move = to;
	line = lines[to.line].id;
	next = 0;
	float all = 0.f;
	Vector from = feet;
	for (uint32_t i = 0; i < to.numPlaces; i++) {
		all += length(minus(to.places[i], from));
		from = to.places[i];
	}
	left = 0.5f + 1.5f * all / speed; // an assumption
}

bool CoverTravel::Update(const std::vector<CoverLine>& lines, VectorArg feet, float seconds, Vector& place, CoverSpot& arrived) {
	if (!on)
		return false;
	on = false;
	const auto at = std::find_if(lines.begin(), lines.end(), [&](const CoverLine& l) { return l.id == line; });
	if (at == lines.end() || size_t(move.segment) + 1 >= at->points.size())
		return false;
	while (next < move.numPlaces && length(minus(move.places[next], feet)) < 1.f)
		next++;
	if (next == move.numPlaces) {
		arrived.line = int32_t(at - lines.begin());
		arrived.segment = move.segment;
		return true;
	}
	left -= seconds;
	if (!(left > 0.f))
		return false;
	place = move.places[next];
	place.z = feet.z;
	return on = true;
}

// As far past the end as one stops before it
static Vector COVER_StepOut(const CoverRun& run, VectorArg feet, bool right, const CoverTuning& tuning) {
	const Vector end = right ? run.right : run.left;
	const float side = right ? tuning.end : -tuning.end;
	return {end.x + run.normal.x * tuning.wall - run.normal.y * side, end.y + run.normal.y * tuning.wall + run.normal.x * side, feet.z, 0.f};
}

CoverAim::Way CoverAim::Find(const CoverRun& run, const Input& input, const CoverTuning& tuning, const CoverIsFree& isFree) {
	constexpr float aside = 100.f; // degrees. Who looks away from the wall shoots from where they are
	const Vector right {-run.normal.y, run.normal.x, 0.f, 0.f};
	const Vector look = direction(input.look);
	const float angle = std::atan2(level(look, right), -level(look, run.normal)) / radians;
	if (!(std::fabs(angle) <= aside) || length(look) == 0.f)
		return None;
	if (input.low)
		return Over;
	const auto isOpen = [&](bool toRight) {
		return COVER_IsAtEnd(run, input.feet, toRight, tuning) && (!isFree || isFree(input.feet, COVER_StepOut(run, input.feet, toRight, tuning)));
	};
	const bool first = angle >= 0.f;
	return isOpen(first) ? first ? Right : Left : isOpen(!first) ? first ? Left : Right : None;
}

void CoverAim::Update(const CoverRun& run, const Input& input, float seconds, const CoverTuning& tuning, const CoverIsFree& isFree) {
	constexpr float longest = 0.6f, stays = 0.5f; // seconds: then one shoots from where one is, and then one goes back
	fires = false;
	if (way == None) {
		if (!input.aims && !input.pressed)
			return;
		way = Find(run, input, tuning, isFree);
		if (way == None)
			return;
		since = idle = 0.f;
		ready = waits = false;
		if (way != Over)
			place = COVER_StepOut(run, input.feet, way == Right, tuning);
	}
	since += seconds;
	waits |= input.pressed;
	if (!ready)
		ready = since >= longest || (way == Over ? !input.crouched : length(minus(place, input.feet)) < 5.f);
	if (ready && std::exchange(waits, false))
		fires = true;
	idle = input.aims || input.pressed || !ready ? 0.f : idle + seconds;
	if (idle >= stays) {
		way = None;
		ready = false;
	}
}
