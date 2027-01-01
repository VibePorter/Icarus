#include <limits>
#include "Patrol.h"
#include "game/dtp/objecttypes/npcintro.h"

using namespace cdc;
using dtp::WaypointNode;
using dtp::WaypointSet;

int32_t PATROL_Next(const WaypointSet& set, int32_t node, int8_t& direction, bool& blocked, const std::function<bool(int32_t)>& canReach) {
	const int32_t count = set.numNodes <= uint32_t(std::numeric_limits<int32_t>::max()) ? int32_t(set.numNodes) : 0;
	if (node < 0 || node >= count || count < 2)
		return -1;
	int32_t next = node;
	do {
		if (set.mode == WaypointSet::Loop) {
			next = next + 1 < count ? next + 1 : 0;
		} else if (set.mode == WaypointSet::BackAndForth) {
			next += direction;
			if (next < 0 || next >= count) {
				next = next < 0 ? 1 : count - 2;
				direction = int8_t(-direction);
			}
		} else if (++next >= count) {
			return blocked ? node : -1;
		}
		if (canReach(next))
			return next;
		blocked = true;
	} while (next != node);
	return -1;
}

int32_t PATROL_Nearest(const WaypointSet& set, VectorArg from) {
	int32_t nearest = -1;
	float least = std::numeric_limits<float>::max();
	for (uint32_t i = 0; i < set.numNodes; i++) {
		if (set.nodes[i].kind == WaypointNode::Unknown8)
			continue;
		const Vector at = PATROL_Position(set, int32_t(i));
		const float x = at.x - from.x, y = at.y - from.y, z = at.z - from.z, distance = x * x + y * y + z * z;
		if (distance < least)
			least = distance, nearest = int32_t(i);
	}
	return nearest;
}

static Vector transform(const WaypointSet& set, const float (&v)[4], float w) {
	float out[3];
	for (uint32_t i = 0; i < 3; i++)
		out[i] = v[0] * set.matrix[0][i] + v[1] * set.matrix[1][i] + v[2] * set.matrix[2][i] + w * set.matrix[3][i];
	return {out[0], out[1], out[2], 0.f};
}

Vector PATROL_Position(const WaypointSet& set, int32_t node) { return transform(set, set.nodes[node].position, 1.f); }
Vector PATROL_Facing(const WaypointSet& set, int32_t node) { return transform(set, set.nodes[node].axes[1], 0.f); }

PatrolStop PATROL_StopAt(const WaypointSet& set, int32_t index, bool blocked, uint32_t roll, float random) {
	const WaypointNode& node = set.nodes[index];
	const auto stops = [&](uint32_t percent, bool always) { // 0x639BE0
		const int8_t chance = always ? 100 : int8_t(percent);
		return chance > 0 && int32_t(roll) <= chance;
	};
	const auto between = [&](float min, float max) { return min + (max - min) * random; };
	switch (node.kind) {
	case WaypointNode::WaitForever:
		return {PatrolStop::Stand, true};
	case WaypointNode::Wait:
		if (!node.wait)
			break;
		return stops(node.wait->percent, blocked) ? PatrolStop {PatrolStop::Stand, false, between(node.wait->min, node.wait->max)} : PatrolStop {};
	case WaypointNode::LookAt: case WaypointNode::LookForever:
		if (!node.look || !node.look->point || !stops(node.look->percent, blocked))
			return {};
		return node.kind == WaypointNode::LookForever ? PatrolStop {PatrolStop::Look, true} :
			PatrolStop {PatrolStop::Look, false, between(node.look->min, node.look->max)};
	case WaypointNode::Here: case WaypointNode::AtAnchor: {
		const dtp::NpcOccupations *list = node.kind == WaypointNode::Here ? node.here : node.atAnchor ? &node.atAnchor->list : nullptr;
		if (!list || !list->count || !stops(list->percent, false))
			return {};
		return {PatrolStop::Occupation, set.numNodes == 1 || (list->stays & 0xFF)};
	}
	}
	return blocked ? PatrolStop {PatrolStop::Stand, false, 2.f} : PatrolStop {};
}
