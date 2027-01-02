#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <functional>
#include <limits>
#include <utility>
#include "SoundRooms.h"
#include "cdcResource/SectionBlock.h"

namespace cdc {

SoundDistances gSoundDistances;
SoundRooms gSoundRooms;

static constexpr uint32_t roomBytes = 0x50, planeBytes = 0x60, portalBytes = 0x40, pointBytes = 0x10;
static constexpr uint32_t maxRooms = 4096, maxPortals = 1024, maxPoints = 64;
static constexpr float closed = 1e-4f; // nothing is heard through a room below this
static constexpr float never = std::numeric_limits<float>::max();

static Vector3 minus(const Vector3& a, const Vector3& b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
static Vector3 along(const Vector3& a, const Vector3& b, float t) { return {a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t, a.z + (b.z - a.z) * t}; }
static float dot(const Vector3& a, const Vector3& b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
static Vector3 cross(const Vector3& a, const Vector3& b) { return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }
static float length(const Vector3& a) { return std::sqrt(dot(a, a)); }
static bool isFinite(const Vector3& a) { return std::isfinite(a.x) && std::isfinite(a.y) && std::isfinite(a.z); }

float SoundDistances::At(const uint8_t (&curve)[16], float distance, float radius) const {
	const float from = distance < radius ? std::min(std::max(nearest, distance), radius) : radius; // also for NaN
	const float t = radius > nearest ? (from - nearest) / (radius - nearest) : 1.f;
	const float u = std::clamp(t, 0.f, 1.f) * 15.f;
	const uint32_t i = uint32_t(u), j = std::min(i + 1, 15u);
	return (curve[i] + (float(curve[j]) - float(curve[i])) * (u - float(i))) / 255.f;
}

// Loading

bool SoundRooms::Load(const SectionRecord *record, uintptr_t address, uint32_t unit) {
	Remove(unit);
	if (!address)
		return true;
	SectionReader header(record), list(record), planes(record), portals(record), points(record);
	const auto read = [&] {
		if (!header.open(address, 1, 8))
			return false;
		const uint32_t count = header.raw(0);
		const uintptr_t first = header.follow(4);
		if (!count)
			return true;
		if (count > maxRooms || !list.open(first, count, roomBytes))
			return false;
		Level level {unit, std::vector<Room>(count), {}};
		for (uint32_t i = 0; i < count; i++) {
			const uint32_t at = i * roomBytes;
			Room& room = level.rooms[i];
			room.id = int32_t(list.raw(at));
			room.openness = std::clamp(list.real(at + 4), 0.f, 1.f);
			const uint32_t numPortals = list.raw(at + 0x3C) & 0xFFFF;
			if (!std::isfinite(room.openness) || numPortals > maxPortals || !planes.open(list.follow(at + 0x38), 1, planeBytes) ||
				(numPortals && !portals.open(list.follow(at + 0x40), numPortals, portalBytes)))
				return false;
			for (uint32_t k = 0; k < 24; k++)
				if (!std::isfinite(room.planes[k / 4][k % 4] = planes.real(k * 4)))
					return false;
			for (uint32_t k = 0; k < numPortals; k++) {
				const uint32_t from = k * portalBytes, numPoints = portals.raw(from + 0x20);
				const uintptr_t offset = portals.follow(from + 0x30) - first;
				if (offset % roomBytes || offset / roomBytes >= count || numPoints < 3 || numPoints > maxPoints ||
					!points.open(portals.follow(from + 0x24), numPoints, pointBytes))
					return false;
				Portal portal {uint32_t(offset / roomBytes), {portals.real(from + 0x10), portals.real(from + 0x14), portals.real(from + 0x18)}, {}};
				for (uint32_t p = 0; p < numPoints; p++) {
					portal.points.push_back({points.real(p * pointBytes), points.real(p * pointBytes + 4), points.real(p * pointBytes + 8)});
					if (!isFinite(portal.points.back()))
						return false;
				}
				if (!isFinite(portal.center))
					return false;
				room.portals.push_back(std::move(portal));
			}
			level.authored.push_back(room.openness);
		}
		levels.push_back(std::move(level));
		return true;
	};
	if (!read()) {
		std::fprintf(stderr, "Level: malformed sound rooms\n");
		return false;
	}
	for (auto& change : changes)
		if (Room *room = change.unit == unit ? Find(unit, change.room) : nullptr)
			room->openness = change.openness;
	return true;
}

void SoundRooms::Remove(uint32_t unit) {
	isSearched = false;
	levels.erase(std::remove_if(levels.begin(), levels.end(), [&](auto& level) { return level.unit == unit; }), levels.end());
	fades.erase(std::remove_if(fades.begin(), fades.end(), [&](auto& fade) { return fade.unit == unit; }), fades.end());
}

// Openness

SoundRooms::Room *SoundRooms::Find(uint32_t unit, int32_t id) {
	for (auto& level : levels)
		if (level.unit == unit && id != -1)
			for (auto& room : level.rooms)
				if (room.id == id)
					return &room;
	return nullptr;
}

float SoundRooms::Openness(uint32_t unit, int32_t id) const {
	const Room *room = const_cast<SoundRooms*>(this)->Find(unit, id);
	return room ? room->openness : -1.f;
}

void SoundRooms::SetOpenness(uint32_t unit, int32_t id, float openness, float seconds) {
	Room *room = Find(unit, id);
	if (!room || !std::isfinite(openness) || !std::isfinite(seconds))
		return;
	openness = std::clamp(openness, 0.f, 1.f);
	const auto change = std::find_if(changes.begin(), changes.end(), [&](auto& change) { return change.unit == unit && change.room == id; });
	if (change == changes.end())
		changes.push_back({unit, id, openness});
	else
		change->openness = openness;
	fades.erase(std::remove_if(fades.begin(), fades.end(), [&](auto& fade) { return fade.unit == unit && fade.room == id; }), fades.end());
	if (seconds > 0.f) {
		fades.push_back({unit, id, openness, seconds});
	} else {
		room->openness = openness;
		isSearched = false;
	}
}

void SoundRooms::Update(float seconds) {
	if (!(seconds > 0.f) || fades.empty())
		return;
	for (auto& fade : fades) {
		if (Room *room = Find(fade.unit, fade.room))
			room->openness = seconds >= fade.left ? fade.to : room->openness + (fade.to - room->openness) * (seconds / fade.left);
		fade.left -= seconds;
	}
	fades.erase(std::remove_if(fades.begin(), fades.end(), [](auto& fade) { return fade.left <= 0.f; }), fades.end());
	isSearched = false;
}

void SoundRooms::Restore(const std::vector<Change>& from) {
	const auto wanted = from; // may be our own
	changes.clear();
	fades.clear();
	isSearched = false;
	for (auto& level : levels)
		for (size_t i = 0; i < level.rooms.size(); i++)
			level.rooms[i].openness = level.authored[i];
	for (auto& change : wanted) {
		if (Room *room = Find(change.unit, change.room))
			room->openness = change.openness;
		changes.push_back(change);
	}
}

// Ways

static float outside(const SoundRooms::Room& room, const Vector3& at) { // 0x5E0870, zero or less is inside
	float distance = -never;
	for (auto& p : room.planes)
		distance = std::max(distance, p[0] * at.x + p[1] * at.y + p[2] * at.z + p[3]);
	return distance;
}

// The room around a place, otherwise the nearest one. Levels with a single room are backgrounds and come last. 0x5E1C70
bool SoundRooms::FindPlace(const Vector3& at, Place& place) const {
	for (const bool isBackground : {false, true}) {
		float nearest = never;
		for (uint32_t i = 0; i < levels.size(); i++) {
			auto& rooms = levels[i].rooms;
			if ((rooms.size() == 1) != isBackground)
				continue;
			for (uint32_t k = 0; k < rooms.size(); k++) {
				const float distance = outside(rooms[k], at);
				if (distance < nearest) {
					nearest = distance;
					place = {i, k};
				}
				if (distance <= 0.f)
					return true;
			}
		}
		if (nearest < never)
			return true;
	}
	return false;
}

static float costOf(const SoundRooms::Room& room, float closing) { // 0x5E1F10
	if (room.openness <= closed)
		return never;
	return room.openness >= 1.f ? 0.f : -closing * std::log2(room.openness);
}

void SoundRooms::Search(const Vector3& listener, Place place, float closing) { // 0x5E2AC0
	auto& rooms = levels[place.level].rooms;
	if (isSearched && searchedLevel == place.level && searchedClosing == closing && !starts.empty() && starts[0] == place.room &&
		searchedFrom.x == listener.x && searchedFrom.y == listener.y && searchedFrom.z == listener.z)
		return;
	isSearched = true;
	searchedLevel = place.level;
	searchedClosing = closing;
	searchedFrom = listener;
	starts = {place.room};
	if (outside(rooms[place.room], listener) <= 0.f) // boxes overlap, 0x5E2880
		for (auto& portal : rooms[place.room].portals)
			if (outside(rooms[portal.to], listener) < 0.f && std::find(starts.begin(), starts.end(), portal.to) == starts.end())
				starts.push_back(portal.to);

	std::vector<uint32_t> first(rooms.size()); // steps of each room
	steps.clear();
	for (uint32_t i = 0; i < rooms.size(); i++) {
		first[i] = uint32_t(steps.size());
		for (uint32_t k = 0; k < rooms[i].portals.size(); k++)
			steps.push_back({i, k, -1, never, false});
	}
	const auto isStart = [&](uint32_t room) { return std::find(starts.begin(), starts.end(), room) != starts.end(); };
	using Entry = std::pair<float, uint32_t>;
	std::vector<Entry> open; // a heap
	const auto reach = [&](uint32_t room, const Vector3& from, float length, int32_t before) {
		const float cost = costOf(rooms[room], closing);
		for (uint32_t k = 0; cost < never && k < rooms[room].portals.size(); k++) {
			auto& portal = rooms[room].portals[k];
			Step& step = steps[first[room] + k];
			const float total = length + cost + cdc::length(minus(portal.center, from));
			if (isStart(portal.to) || total >= step.length)
				continue;
			step.length = total;
			step.before = before;
			open.push_back({total, first[room] + k});
			std::push_heap(open.begin(), open.end(), std::greater<Entry>());
		}
	};
	for (const uint32_t room : starts)
		reach(room, listener, 0.f, -1);
	while (!open.empty()) {
		std::pop_heap(open.begin(), open.end(), std::greater<Entry>());
		const auto [length, index] = open.back();
		open.pop_back();
		Step& step = steps[index];
		if (step.isDone || length > step.length)
			continue;
		step.isDone = true;
		auto& portal = rooms[step.room].portals[step.portal];
		reach(portal.to, portal.center, length, int32_t(index));
	}
}

Vector3 SoundRooms::Nearest(const std::vector<Vector3>& polygon, const Vector3& a, const Vector3& b) {
	Vector3 normal {};
	for (size_t i = 1; i + 1 < polygon.size(); i++) { // for a convex one all have the same direction
		const Vector3 n = cross(minus(polygon[i], polygon[0]), minus(polygon[i + 1], polygon[0]));
		normal = {normal.x + n.x, normal.y + n.y, normal.z + n.z};
	}
	const float size = length(normal);
	Vector3 best = polygon[0];
	float least = never;
	const auto offer = [&](const Vector3& on, const Vector3& line) {
		const Vector3 between = minus(on, line);
		if (const float distance = dot(between, between); distance < least) {
			least = distance;
			best = on;
		}
	};
	const auto isInside = [&](const Vector3& p) {
		for (size_t i = 0; i < polygon.size(); i++)
			if (dot(cross(minus(polygon[(i + 1) % polygon.size()], polygon[i]), minus(p, polygon[i])), normal) < 0.f)
				return false;
		return true;
	};
	const Vector3 line = minus(b, a);
	if (size > 0.f) {
		normal = {normal.x / size, normal.y / size, normal.z / size};
		const float from = dot(minus(a, polygon[0]), normal), to = dot(minus(b, polygon[0]), normal);
		if (from != to && (from <= 0.f) != (to <= 0.f))
			if (const Vector3 through = along(a, b, from / (from - to)); isInside(through))
				return through;
		for (auto [end, height] : {std::pair(a, from), std::pair(b, to)})
			if (const Vector3 on {end.x - normal.x * height, end.y - normal.y * height, end.z - normal.z * height}; isInside(on))
				offer(on, end);
	}
	for (size_t i = 0; i < polygon.size(); i++) { // two lines
		const Vector3 &p = polygon[i], &q = polygon[(i + 1) % polygon.size()];
		const Vector3 edge = minus(q, p), gap = minus(a, p);
		const float aa = dot(line, line), ee = dot(edge, edge), ae = dot(line, edge), ag = dot(line, gap), eg = dot(edge, gap);
		const float area = aa * ee - ae * ae;
		float s = area > 1e-6f * aa * ee ? std::clamp((ae * eg - ag * ee) / area, 0.f, 1.f) : 0.f;
		const float t = ee > 0.f ? std::clamp((ae * s + eg) / ee, 0.f, 1.f) : 0.f;
		if (aa > 0.f)
			s = std::clamp((ae * t - ag) / aa, 0.f, 1.f);
		offer(along(p, q, t), along(a, b, s));
	}
	return best;
}

SoundRooms::Heard SoundRooms::Hear(const Vector3& listener, const Vector3& sound, float radius, const SoundDistances& distances) { // 0x5E5710, 0x5E5B90
	const auto toward = [&](const Vector3& to, float distance) -> Heard {
		const Vector3 way = minus(to, listener);
		const float size = length(way);
		return {true, size > 0.f ? Vector3 {way.x / size, way.y / size, way.z / size} : Vector3 {}, distance};
	};
	const float straight = length(minus(sound, listener));
	Place from, to;
	if (!isFinite(listener) || !isFinite(sound) || !(radius > 0.f) || !FindPlace(listener, from) || !FindPlace(sound, to) || from.level != to.level)
		return toward(sound, straight);
	const Heard silence {false, {}, never};
	if (straight > radius) // no way is shorter
		return silence;
	const float closing = distances.closing;
	Search(listener, from, closing);
	auto& rooms = levels[from.level].rooms;
	const float cost = costOf(rooms[to.room], closing);
	if (cost == never)
		return silence;
	if (std::find(starts.begin(), starts.end(), to.room) != starts.end())
		return straight + cost <= radius ? toward(sound, straight + cost) : silence;

	// Up to three ways, each through another portal of the room
	std::vector<std::pair<float, int32_t>> ways;
	for (uint32_t i = 0; i < steps.size(); i++) {
		if (!steps[i].isDone)
			continue;
		auto& portal = rooms[steps[i].room].portals[steps[i].portal];
		if (portal.to == to.room)
			ways.push_back({steps[i].length + length(minus(sound, portal.center)), int32_t(i)});
	}
	std::sort(ways.begin(), ways.end());
	Heard heard = silence;
	Vector3 sum {};
	for (size_t w = 0; w < ways.size() && w < 3; w++) {
		std::vector<Vector3> points {sound};
		std::vector<const Portal*> portals {nullptr};
		float total = cost;
		for (int32_t i = ways[w].second; i >= 0; i = steps[i].before) {
			portals.push_back(&rooms[steps[i].room].portals[steps[i].portal]);
			points.push_back(portals.back()->center);
			total += costOf(rooms[steps[i].room], closing);
		}
		points.push_back(listener);
		// Around corners instead of through the middle of each portal: from the sound to the listener and back. 0x5E09B0
		for (size_t i = 1; i + 1 < points.size(); i++)
			points[i] = Nearest(portals[i]->points, points.back(), points[i - 1]);
		for (size_t i = points.size() - 2; i > 0; i--)
			points[i] = Nearest(portals[i]->points, points[i + 1], points[i - 1]);
		for (size_t i = 1; i < points.size(); i++)
			total += length(minus(points[i], points[i - 1]));
		if (!(total <= radius))
			continue;
		size_t next = points.size() - 2; // the listener can stand in the first portal
		while (next > 0 && length(minus(points[next], listener)) < 1.f)
			next--;
		const Heard way = toward(points[next], total);
		const float weight = distances.At(distances.volume, total, radius);
		sum = {sum.x + way.direction.x * weight, sum.y + way.direction.y * weight, sum.z + way.direction.z * weight};
		if (!heard.isHeard || total < heard.distance)
			heard = way;
	}
	if (const float size = length(sum); heard.isHeard && size > 1e-3f)
		heard.direction = {sum.x / size, sum.y / size, sum.z / size};
	return heard;
}

}
