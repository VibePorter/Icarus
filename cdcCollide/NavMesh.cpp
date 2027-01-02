#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <functional>
#include <queue>
#include <set>
#include <unordered_map>
#include <utility>
#include "NavMesh.h"

namespace cdc {
namespace {

constexpr size_t headerBytes = 0x30, graphBytes = 0x13C, areaBytes = 0x34, edgeBytes = 24;
constexpr uint32_t fileVersion = 2, graphVersion = 0x1C, graphSection = 0x10000;
constexpr float above = 474.f, below = 316.f; // how far a point can be from its floor, 1.5 m and 1 m

struct Bytes {
	const char *start;
	size_t size;

	uint32_t word(size_t at) const { uint32_t v; std::memcpy(&v, start + at, 4); return v; }
	bool floats(size_t at, float *out, int count) const {
		std::memcpy(out, start + at, count * sizeof(float));
		return std::all_of(out, out + count, [](float f) { return std::isfinite(f); });
	}
};

float side(const float *a, const float *b, const float *p) { // positive if p is left of a to b
	return (b[0] - a[0]) * (p[1] - a[1]) - (b[1] - a[1]) * (p[0] - a[0]);
}

float distance(VectorArg a, VectorArg b) {
	return std::sqrt((a.x - b.x) * (a.x - b.x) + (a.y - b.y) * (a.y - b.y) + (a.z - b.z) * (a.z - b.z));
}

// Where a line crosses an edge from above, or the end of the edge that is nearer
Vector cross(const float *a, const float *b, VectorArg from, VectorArg to) {
	const float s = side(from.vec128, to.vec128, a), t = side(from.vec128, to.vec128, b);
	float part;
	if (s * t < 0.f)
		part = s / (s - t);
	else
		part = std::fabs(s) <= std::fabs(t) ? 0.f : 1.f;
	return {a[0] + (b[0] - a[0]) * part, a[1] + (b[1] - a[1]) * part, a[2] + (b[2] - a[2]) * part, 0.f};
}

bool readGraph(const Bytes& data, size_t start, size_t areaSize, NavMesh& out) {
	std::unordered_map<uint32_t, int32_t> numbers; // of areas, by their offset
	std::vector<uint32_t> links; // the same offsets, by edge
	const size_t end = start + graphBytes + areaSize;
	for (size_t at = start + graphBytes; at != end;) {
		if (end - at < areaBytes)
			return false;
		NavMesh::Area area {};
		area.first = uint32_t(out.edges.size());
		area.count = data.word(at + 0x28) & 0x7F;
		if (area.count < 3 || (end - at - areaBytes) / edgeBytes < area.count || !data.floats(at + 0x10, area.centre, 3))
			return false;
		numbers[uint32_t(at - start)] = int32_t(out.areas.size());
		at += areaBytes;
		for (uint32_t i = 0; i < area.count; i++, at += edgeBytes) {
			NavMesh::Edge edge {};
			if (!data.floats(at + 4, edge.corner, 3))
				return false;
			links.push_back(data.word(at));
			out.edges.push_back(edge);
		}
		for (uint32_t i = 0; i < area.count; i++) {
			const float *a = out.edges[area.first + i].corner, *b = out.edges[area.first + (i + 1) % area.count].corner;
			for (int k = 0; k < 3; k++) {
				const int u = (k + 1) % 3, v = (k + 2) % 3;
				area.normal[k] += (a[u] - b[u]) * (a[v] + b[v] - 2.f * area.centre[v]);
			}
		}
		out.areas.push_back(area);
	}
	for (size_t i = 0; i < links.size(); i++) {
		const auto found = links[i] ? numbers.find(links[i]) : numbers.end();
		if (links[i] && found == numbers.end())
			return false;
		out.edges[i].neighbour = links[i] ? found->second : -1;
	}
	return true;
}

}

bool NavMesh::Read(const void *section, size_t size, uint32_t layer, NavMesh& out) {
	out = {};
	if (!section || size < 4 + headerBytes)
		return false;
	Bytes data {static_cast<const char*>(section) + 4, size - 4};
	const uint32_t length = data.word(8);
	if (data.word(0) != 0 || data.word(4) != fileVersion || data.word(0x18) != graphSection || length > data.size - 0x18)
		return false;
	const size_t end = 0x18 + size_t(length);
	size_t best = 0;
	float bestRadius = 0.f;
	for (size_t at = headerBytes; end - at >= graphBytes;) {
		const uint32_t areaSize = data.word(at + 8), total = data.word(at + 0xC);
		float radius;
		if (data.word(at) != graphVersion || total < graphBytes || total > end - at || areaSize > total - graphBytes ||
			!data.floats(at + 0x18, &radius, 1))
			return false;
		const bool wanted = data.word(at + 4) == layer;
		if (!best || wanted || radius < bestRadius)
			best = at, bestRadius = radius;
		if (wanted)
			break;
		at += total;
		if (at > end)
			return false;
	}
	if (!best)
		return false;
	out.layer = data.word(best + 4);
	out.radius = bestRadius;
	if (readGraph(data, best, data.word(best + 8), out))
		return true;
	out = {};
	return false;
}

float NavMesh::HeightAt(const Area& area, float x, float y) const {
	const float *n = area.normal, *c = area.centre;
	return std::fabs(n[2]) < 1e-3f ? c[2] : c[2] - (n[0] * (x - c[0]) + n[1] * (y - c[1])) / n[2];
}

int32_t NavMesh::Find(VectorArg point, float reach, Vector *on) const {
	int32_t best = -1;
	float bestDistance = 0.f;
	for (size_t i = 0; i < areas.size(); i++) {
		const Area& area = areas[i];
		float x = point.x, y = point.y, away = 0.f;
		bool inside = true;
		for (uint32_t k = 0; k < area.count && inside; k++)
			inside = side(edges[area.first + k].corner, edges[area.first + (k + 1) % area.count].corner, point.vec128) >= 0.f;
		if (!inside) {
			away = INFINITY;
			for (uint32_t k = 0; k < area.count; k++) {
				const float *a = edges[area.first + k].corner, *b = edges[area.first + (k + 1) % area.count].corner;
				const float dx = b[0] - a[0], dy = b[1] - a[1], length = dx * dx + dy * dy;
				const float t = length > 0.f ? std::clamp(((point.x - a[0]) * dx + (point.y - a[1]) * dy) / length, 0.f, 1.f) : 0.f;
				const float px = a[0] + dx * t, py = a[1] + dy * t;
				const float d = std::hypot(point.x - px, point.y - py);
				if (d < away)
					away = d, x = px, y = py;
			}
			if (!(away <= reach))
				continue;
		}
		const float z = HeightAt(area, x, y), up = point.z - z;
		if (up > above || up < -below)
			continue;
		const float total = std::hypot(away, up);
		if (best >= 0 && total >= bestDistance)
			continue;
		best = int32_t(i), bestDistance = total;
		if (on)
			*on = {x, y, z, 0.f};
	}
	return best;
}

std::vector<uint32_t> NavMesh::Corridor(uint32_t from, uint32_t to, VectorArg start, VectorArg goal) const { // A*
	struct Reached {
		float cost = INFINITY;
		Vector at {};
		uint32_t edge = 0; // that led here
		uint32_t before = 0;
		bool done = false;
	};
	std::vector<Reached> reached(areas.size());
	using Next = std::pair<float, uint32_t>;
	std::priority_queue<Next, std::vector<Next>, std::greater<Next>> open;
	reached[from].cost = 0.f;
	reached[from].at = start;
	open.push({distance(start, goal), from});
	while (!open.empty()) {
		const uint32_t current = open.top().second;
		open.pop();
		if (reached[current].done)
			continue;
		reached[current].done = true;
		if (current == to)
			break;
		const Area& area = areas[current];
		const Reached here = reached[current];
		for (uint32_t k = 0; k < area.count; k++) {
			const Edge& edge = edges[area.first + k];
			if (edge.neighbour < 0 || reached[edge.neighbour].done)
				continue;
			const Vector at = cross(edge.corner, edges[area.first + (k + 1) % area.count].corner, here.at, goal);
			const float cost = here.cost + distance(here.at, at);
			Reached& next = reached[edge.neighbour];
			if (cost >= next.cost)
				continue;
			next = {cost, at, area.first + k, current, false};
			open.push({cost + distance(at, goal), uint32_t(edge.neighbour)});
		}
	}
	std::vector<uint32_t> result;
	if (reached[to].done)
		for (uint32_t at = to; at != from; at = reached[at].before)
			result.push_back(reached[at].edge);
	std::reverse(result.begin(), result.end());
	return result;
}

bool NavObstacle::Make(VectorArg min, VectorArg max, const float (&scale)[3], const float (&offset)[3], MatrixArg place, NavObstacle& out) {
	float middle[3], half[3];
	for (int i = 0; i < 3; i++) {
		middle[i] = (min.vec128[i] + max.vec128[i]) / 2.f + offset[i];
		half[i] = std::fabs((max.vec128[i] - min.vec128[i]) / 2.f * scale[i]);
	}
	std::vector<std::array<float, 2>> points;
	out.bottom = INFINITY, out.top = -INFINITY;
	for (int k = 0; k < 8; k++) {
		float at[3];
		for (int i = 0; i < 3; i++) {
			at[i] = place.m[3][i];
			for (int j = 0; j < 3; j++)
				at[i] += place.m[j][i] * (middle[j] + (k >> j & 1 ? half[j] : -half[j]));
			if (!std::isfinite(at[i]))
				return false;
		}
		points.push_back({at[0], at[1]});
		out.bottom = std::min(out.bottom, at[2]);
		out.top = std::max(out.top, at[2]);
	}
	// The axis of the model that is the most upright one does not count for the directions
	int up = 0;
	for (int j = 1; j < 3; j++)
		if (std::fabs(place.m[j][2]) * half[j] > std::fabs(place.m[up][2]) * half[up])
			up = j;
	int along = (up + 1) % 3;
	const int other = (up + 2) % 3;
	if (std::hypot(place.m[other][0], place.m[other][1]) * half[other] > std::hypot(place.m[along][0], place.m[along][1]) * half[along])
		along = other;
	float x = place.m[along][0], y = place.m[along][1];
	const float length = std::hypot(x, y);
	if (!(length > 0.f))
		return false;
	x /= length, y /= length;
	float low[2] {INFINITY, INFINITY}, high[2] {-INFINITY, -INFINITY};
	for (const auto& p : points) {
		const float a[2] {p[0] * x + p[1] * y, p[1] * x - p[0] * y};
		for (int i = 0; i < 2; i++)
			low[i] = std::min(low[i], a[i]), high[i] = std::max(high[i], a[i]);
	}
	if (!(high[0] > low[0] && high[1] > low[1]))
		return false;
	const float corners[4][2] {{low[0], low[1]}, {high[0], low[1]}, {high[0], high[1]}, {low[0], high[1]}};
	for (int i = 0; i < 4; i++) {
		out.corner[i][0] = corners[i][0] * x - corners[i][1] * y;
		out.corner[i][1] = corners[i][0] * y + corners[i][1] * x;
	}
	return true;
}

namespace {

constexpr float tall = 632.f; // 2 m, people
constexpr float small = 0.05f; // closer points are the same
constexpr float thin = 0.5f; // such pieces are left out. More than the tolerance of `join`

struct Opening {
	float from, to; // along the edge
	int32_t neighbour;
};
struct Piece { // of an area
	uint32_t area;
	std::vector<std::array<float, 3>> corners;
	std::vector<std::vector<Opening>> openings; // of each edge
};

// Keeps what is left of the line, and gives what is right of it
std::vector<std::array<float, 3>> cut(std::vector<std::array<float, 3>>& corners, const float *a, const float *b) {
	std::vector<std::array<float, 3>> left, right;
	const float length = std::hypot(b[0] - a[0], b[1] - a[1]);
	for (size_t i = 0; i < corners.size(); i++) {
		const auto& p = corners[i], &q = corners[(i + 1) % corners.size()];
		float s = side(a, b, p.data()) / length, t = side(a, b, q.data()) / length;
		if (std::fabs(s) < small) s = 0.f;
		if (std::fabs(t) < small) t = 0.f;
		if (s >= 0.f) left.push_back(p);
		if (s <= 0.f) right.push_back(p);
		if (s * t < 0.f) {
			const float part = s / (s - t);
			const std::array<float, 3> at {p[0] + (q[0] - p[0]) * part, p[1] + (q[1] - p[1]) * part, p[2] + (q[2] - p[2]) * part};
			left.push_back(at);
			right.push_back(at);
		}
	}
	auto size = [&](const std::vector<std::array<float, 3>>& points) {
		float most = 0.f;
		for (const auto& p : points) most = std::max(most, std::fabs(side(a, b, p.data())) / length);
		return points.size() < 3 ? 0.f : most;
	};
	corners = size(left) > thin ? left : std::vector<std::array<float, 3>> {};
	return size(right) > thin ? right : std::vector<std::array<float, 3>> {};
}

// Joins two edges that run in opposite directions where they are side by side
void join(Piece& p, int32_t pNumber, Piece& q, int32_t qNumber) {
	for (size_t i = 0; i < p.corners.size(); i++) {
		const auto& a = p.corners[i], &b = p.corners[(i + 1) % p.corners.size()];
		const float length = std::hypot(b[0] - a[0], b[1] - a[1]);
		if (length < small)
			continue;
		for (size_t k = 0; k < q.corners.size(); k++) {
			const auto& c = q.corners[k], &d = q.corners[(k + 1) % q.corners.size()];
			const float other = std::hypot(d[0] - c[0], d[1] - c[1]);
			if (other < small || (b[0] - a[0]) * (d[0] - c[0]) + (b[1] - a[1]) * (d[1] - c[1]) >= 0.f ||
				std::fabs(side(a.data(), b.data(), c.data())) > 4.f * small * length || std::fabs(side(a.data(), b.data(), d.data())) > 4.f * small * length)
				continue;
			auto along = [&](const std::array<float, 3>& from, const std::array<float, 3>& to, const std::array<float, 3>& point, float size) {
				return ((point[0] - from[0]) * (to[0] - from[0]) + (point[1] - from[1]) * (to[1] - from[1])) / size;
			};
			const float first = std::max(0.f, along(a, b, d, length)), last = std::min(length, along(a, b, c, length));
			if (last - first < 1.f)
				continue;
			auto at = [&](float t) { return std::array<float, 3> {a[0] + (b[0] - a[0]) * t / length, a[1] + (b[1] - a[1]) * t / length, 0.f}; };
			p.openings[i].push_back({first, last, qNumber});
			q.openings[k].push_back({std::max(0.f, along(c, d, at(last), other)), std::min(other, along(c, d, at(first), other)), pNumber});
		}
	}
}

}

NavMesh NavMesh::Without(const std::vector<NavObstacle>& obstacles) const {
	std::vector<std::vector<Piece>> pieces(areas.size()); // of the areas that change, and of those next to them
	std::vector<char> changes(areas.size());
	auto whole = [&](uint32_t number) {
		Piece piece {number, {}, {}};
		for (uint32_t k = 0; k < areas[number].count; k++) {
			const float *c = edges[areas[number].first + k].corner;
			piece.corners.push_back({c[0], c[1], c[2]});
		}
		return piece;
	};
	for (const NavObstacle& obstacle : obstacles) {
		float corner[4][2]; // with the distance
		for (int i = 0; i < 4; i++) {
			const float *b = obstacle.corner[(i + 3) % 4], *a = obstacle.corner[i], *n = obstacle.corner[(i + 1) % 4];
			const float before = std::hypot(a[0] - b[0], a[1] - b[1]), after = std::hypot(a[0] - n[0], a[1] - n[1]);
			for (int k = 0; k < 2; k++)
				corner[i][k] = a[k] + radius * ((a[k] - b[k]) / before + (a[k] - n[k]) / after);
		}
		for (uint32_t number = 0; number < areas.size(); number++) {
			const Area& area = areas[number];
			float low[3] {INFINITY, INFINITY, INFINITY}, high[3] {-INFINITY, -INFINITY, -INFINITY};
			for (uint32_t k = 0; k < area.count; k++)
				for (int i = 0; i < 3; i++) {
					low[i] = std::min(low[i], edges[area.first + k].corner[i]);
					high[i] = std::max(high[i], edges[area.first + k].corner[i]);
				}
			bool apart = obstacle.bottom > high[2] + tall || obstacle.top < low[2];
			for (int i = 0; i < 2; i++)
				apart = apart || std::max({corner[0][i], corner[1][i], corner[2][i], corner[3][i]}) <= low[i] ||
					std::min({corner[0][i], corner[1][i], corner[2][i], corner[3][i]}) >= high[i];
			if (apart)
				continue;
			if (!changes[number])
				pieces[number] = {whole(number)};
			std::vector<Piece> left;
			bool any = false;
			for (const Piece& piece : pieces[number]) {
				auto inside = piece.corners;
				std::vector<Piece> parts;
				for (int i = 0; i < 4 && !inside.empty(); i++)
					if (auto part = cut(inside, corner[i], corner[(i + 1) % 4]); !part.empty())
						parts.push_back({number, std::move(part), {}});
				float middle[2] {};
				for (const auto& p : inside)
					middle[0] += p[0] / inside.size(), middle[1] += p[1] / inside.size();
				const float floor = HeightAt(area, middle[0], middle[1]);
				if (inside.empty() || obstacle.bottom > floor + tall || obstacle.top < floor) {
					left.push_back(piece);
					continue;
				}
				any = true;
				left.insert(left.end(), parts.begin(), parts.end());
			}
			if (any)
				changes[number] = 1, pieces[number] = std::move(left);
			else if (!changes[number])
				pieces[number].clear();
		}
	}
	if (std::find(changes.begin(), changes.end(), 1) == changes.end())
		return *this;
	for (uint32_t number = 0; number < areas.size(); number++)
		for (uint32_t k = 0; changes[number] && k < areas[number].count; k++)
			if (const int32_t next = edges[areas[number].first + k].neighbour; next >= 0 && !changes[next] && pieces[next].empty())
				pieces[next] = {whole(uint32_t(next))};

	NavMesh out;
	out.layer = layer, out.radius = radius;
	std::vector<int32_t> first(areas.size()); // number of an area, or of its first piece
	int32_t total = 0;
	for (uint32_t number = 0; number < areas.size(); number++) {
		first[number] = total;
		total += changes[number] ? int32_t(pieces[number].size()) : 1;
		for (Piece& piece : pieces[number])
			piece.openings.resize(piece.corners.size());
	}
	std::set<std::pair<int32_t, int32_t>> joined;
	for (uint32_t number = 0; number < areas.size(); number++) {
		if (pieces[number].empty())
			continue;
		for (size_t i = 0; i < pieces[number].size(); i++)
			for (size_t k = i + 1; k < pieces[number].size(); k++)
				join(pieces[number][i], first[number] + int32_t(i), pieces[number][k], first[number] + int32_t(k));
		for (uint32_t k = 0; k < areas[number].count; k++) {
			const int32_t next = edges[areas[number].first + k].neighbour;
			if (next < 0 || next == int32_t(number) || pieces[next].empty() || !joined.insert(std::minmax(next, int32_t(number))).second)
				continue;
			for (size_t i = 0; i < pieces[number].size(); i++)
				for (size_t j = 0; j < pieces[next].size(); j++)
					join(pieces[number][i], first[number] + int32_t(i), pieces[next][j], first[next] + int32_t(j));
		}
	}
	for (uint32_t number = 0; number < areas.size(); number++) {
		Area area = areas[number];
		if (pieces[number].empty()) {
			if (changes[number]) // nothing is left of it
				continue;
			area.first = uint32_t(out.edges.size());
			for (uint32_t k = 0; k < area.count; k++) {
				Edge edge = edges[areas[number].first + k];
				if (edge.neighbour >= 0)
					edge.neighbour = first[edge.neighbour];
				out.edges.push_back(edge);
			}
			out.areas.push_back(area);
			continue;
		}
		for (Piece& piece : pieces[number]) {
			area.first = uint32_t(out.edges.size());
			for (int i = 0; i < 3; i++)
				area.centre[i] = 0.f;
			for (size_t k = 0; k < piece.corners.size(); k++) {
				const auto& a = piece.corners[k], &b = piece.corners[(k + 1) % piece.corners.size()];
				for (int i = 0; i < 3; i++)
					area.centre[i] += a[i] / piece.corners.size();
				const float length = std::hypot(b[0] - a[0], b[1] - a[1]);
				// An area that did not change keeps its links to areas that did not change either
				const int32_t old = changes[number] ? -1 : edges[areas[number].first + k].neighbour;
				const int32_t rest = old >= 0 && pieces[old].empty() && !changes[old] ? first[old] : -1;
				auto& openings = piece.openings[k];
				std::sort(openings.begin(), openings.end(), [](const Opening& p, const Opening& q) { return p.from < q.from; });
				auto add = [&](float t, int32_t neighbour) {
					const float part = length > 0.f ? t / length : 0.f;
					out.edges.push_back({{a[0] + (b[0] - a[0]) * part, a[1] + (b[1] - a[1]) * part, a[2] + (b[2] - a[2]) * part}, neighbour});
				};
				float at = 0.f;
				for (const Opening& opening : openings) {
					if (opening.from - at > small)
						add(at, rest);
					add(std::max(at, opening.from), opening.neighbour);
					at = std::max(at, opening.to);
				}
				if (openings.empty() || length - at > small)
					add(at, rest);
			}
			area.count = uint32_t(out.edges.size()) - area.first;
			out.areas.push_back(area);
		}
	}
	return out;
}

bool NavMesh::FindPath(VectorArg from, VectorArg to, float reach, std::vector<Vector>& path) const {
	path.clear();
	Vector start, goal;
	const int32_t first = Find(from, reach, &start), last = Find(to, reach, &goal);
	if (first < 0 || last < 0)
		return false;
	const std::vector<uint32_t> corridor = Corridor(uint32_t(first), uint32_t(last), start, goal);
	if (corridor.empty() && first != last)
		return false;

	struct Gate { Vector left, right; };
	std::vector<Gate> gates;
	for (uint32_t number : corridor) {
		// The area of an edge is the last one that starts at it or before
		const auto next = std::upper_bound(areas.begin(), areas.end(), number, [](uint32_t n, const Area& a) { return n < a.first; });
		const Area& area = *std::prev(next);
		const float *a = edges[number].corner, *b = edges[area.first + (number - area.first + 1) % area.count].corner;
		gates.push_back({{b[0], b[1], b[2], 0.f}, {a[0], a[1], a[2], 0.f}});
	}
	gates.push_back({goal, goal});

	// Pulls a string through the gates. Each corner comes with the points where the line before it
	// crosses them, because the floor can bend there.
	path.push_back(start);
	size_t crossed = 0;
	auto add = [&](VectorArg point) {
		if (distance(path.back(), point) > 1.f)
			path.push_back(point);
	};
	auto corner = [&](VectorArg point, size_t gate) {
		const Vector begin = path.back();
		for (; crossed < gate; crossed++)
			add(cross(gates[crossed].right.vec128, gates[crossed].left.vec128, begin, point));
		add(point);
	};
	Vector apex = start, left = start, right = start;
	size_t leftGate = 0, rightGate = 0;
	auto same = [](VectorArg a, VectorArg b) { return std::hypot(a.x - b.x, a.y - b.y) < 0.01f; };
	for (size_t i = 0; i < gates.size(); i++) {
		const Vector newLeft = gates[i].left, newRight = gates[i].right;
		if (side(apex.vec128, right.vec128, newRight.vec128) >= 0.f) {
			if (same(apex, right) || side(apex.vec128, left.vec128, newRight.vec128) < 0.f) {
				right = newRight, rightGate = i;
			} else { // it passed the left side, which is a corner then
				corner(left, leftGate);
				apex = right = left;
				i = rightGate = leftGate;
				continue;
			}
		}
		if (side(apex.vec128, left.vec128, newLeft.vec128) <= 0.f) {
			if (same(apex, left) || side(apex.vec128, right.vec128, newLeft.vec128) > 0.f) {
				left = newLeft, leftGate = i;
			} else {
				corner(right, rightGate);
				apex = left = right;
				i = leftGate = rightGate;
				continue;
			}
		}
	}
	corner(goal, gates.size() - 1);
	return true;
}

}
