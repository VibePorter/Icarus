#include <algorithm>
#include <cmath>
#include <cstring>
#include <functional>
#include <queue>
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
