#include <cmath>
#include <cstdio>
#include <cstring>
#include <iterator>
#include <set>
#include "CollisionData.h"
#include "cdcObjects/ObjectManager.h"
#include "cdcResource/ResolveObject.h"
#include "cdcResource/SectionBlock.h"
#include "cdcWorld/Instance.h"
#include "cdcWorld/Object.h"
#include "cdcWorld/stream.h"
#include "cdcWorld/StreamUnit.h"

using namespace cdc;

namespace {

const SectionRecord *recordOf(const Object& object) {
	const ResolveObject *file = object.trackerID < std::size(objects) ? objects[object.trackerID].resolveObject : nullptr;
	return file ? file->m_pRecord.get() : nullptr;
}

// Nodes of a geometry, see 0x4A9450: two pointers, the kind, the number of words behind the header, a
// runtime pointer, and these words. All start with the center and most have three angles next.
enum Kind : uint32_t { BOX = 1, DISC = 3, WRAP = 6 };
constexpr uint32_t maxDepth = 8;
constexpr uint32_t discCorners = 24;

bool addPoints(const SectionRecord& record, uintptr_t address, uint32_t depth, std::vector<Vector>& points) {
	SectionBlock node;
	if (depth == maxDepth || !node.find(record, address, 1, 0x10))
		return false;
	const uint32_t kind = node.raw(8) & 0xFFFF, words = node.raw(8) >> 16;
	const uint32_t needed = kind == BOX ? 9 : kind == DISC ? 7 : kind == WRAP ? 6 : 0;
	if (!needed || words < needed || !node.find(record, address, 1, 0x10 + needed * 4))
		return false;
	float value[9];
	for (uint32_t i = 0; i < needed; i++) {
		const uint32_t bits = node.raw(0x10 + i * 4);
		std::memcpy(&value[i], &bits, 4);
		if (!std::isfinite(value[i]))
			return false;
	}

	const size_t first = points.size();
	if (kind == BOX) { // half sizes
		for (uint32_t i = 0; i < 8; i++)
			points.push_back({i & 1 ? value[6] : -value[6], i & 2 ? value[7] : -value[7], i & 4 ? value[8] : -value[8], 0.f});
	} else if (kind == DISC) { // across z
		for (uint32_t i = 0; i < discCorners; i++) {
			const float angle = 6.2831853f / discCorners * float(i);
			points.push_back({value[6] * std::cos(angle), value[6] * std::sin(angle), 0.f, 0.f});
		}
	} else { // the smallest convex shape around two others
		for (const uint32_t child : {0u, 4u})
			if (!addPoints(record, node.address(child), depth + 1, points))
				return false;
	}
	if (points.size() > collideMaxHullPoints)
		return false;

	// 0x4CE6A0 takes the angles for radians. The files have degrees: two valves are turned by 45, which only
	// makes the corners of their round shape differ a bit.
	const float sx = std::sin(value[3]), cx = std::cos(value[3]), sy = std::sin(value[4]), cy = std::cos(value[4]);
	const float sz = std::sin(value[5]), cz = std::cos(value[5]);
	for (size_t i = first; i < points.size(); i++) {
		const Vector p = points[i];
		const float y = p.y * cx - p.z * sx, z = p.y * sx + p.z * cx;
		const float x = p.x * cy + z * sy;
		points[i] = {x * cz - y * sz + value[0], x * sz + y * cz + value[1], z * cy - p.x * sy + value[2], 0.f};
	}
	return true;
}

}

bool COLLISION_IsRobot(const Object& object) {
	constexpr uint32_t robot = 5, mostTraits = 64;
	const SectionRecord *record = recordOf(object);
	SectionBlock block;
	if (!record || !object.dtpData || !block.find(*record, reinterpret_cast<uintptr_t>(object.dtpData->TuneDataPtr), 1, 0x10))
		return false;
	const uint32_t count = block.raw(0xC);
	if (count > mostTraits || !block.find(*record, block.address(8), count, 4))
		return false;
	for (uint32_t i = 0; i < count; i++)
		if (block.raw(i * 4) == robot)
			return true;
	return false;
}

bool COLLISION_IsSolidCorpse(const Instance& instance) {
	constexpr uint32_t placedCorpse = 0x40C;
	if (!instance.introData)
		return false;
	for (const StreamUnit& unit : StreamTracker) {
		SectionBlock block;
		if (unit.used && unit.resolveObject && unit.resolveObject->m_pRecord &&
			block.find(*unit.resolveObject->m_pRecord, reinterpret_cast<uintptr_t>(instance.introData), 1, 0x10))
			return block.raw(0) == placedCorpse && uint8_t(block.raw(0xC));
	}
	return false;
}

bool COLLISION_HullPoints(const SectionRecord& record, uintptr_t geometry, std::vector<Vector>& points) {
	points.clear();
	if (addPoints(record, geometry, 0, points))
		return true;
	points.clear();
	return false;
}

std::vector<CollideTriangle> COLLISION_HullFaces(const Object& object, const HHull& hull) {
	const SectionRecord *record = recordOf(object);
	SectionBlock block;
	if (!record || !block.find(*record, reinterpret_cast<uintptr_t>(&hull), 1, sizeof(HHull)))
		return {};
	std::vector<CollideTriangle> faces;
	std::vector<Vector> points;
	if (!COLLISION_HullPoints(*record, block.address(offsetof(HHull, geometry)), points) || !CollideAddHull(points, faces)) {
		static std::set<uint32_t> reported; // shapes are placed every frame
		if (reported.insert(object.dword14).second)
			std::fprintf(stderr, "Object %u: unusable convex shape\n", object.dword14);
	}
	return faces;
}
