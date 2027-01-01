#include <algorithm>
#include <cmath>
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
