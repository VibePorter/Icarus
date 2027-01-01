#include <algorithm>
#include <cmath>
#include <cstdio>
#include <unordered_map>
#include "PatrolUpdate.h"
#include "Barks.h"
#include "HealthUpdate.h"
#include "MovementUpdate.h"
#include "OccupationPlace.h"
#include "Occupations.h"
#include "cdc/dtp/admd.h"
#include "cdcAnim/AnimComponentV2.h"
#include "cdcAnim/AnimGraphRun.h"
#include "cdcCollide/Walk.h"
#include "cdcMath/VectorInlines.h"
#include "cdcWorld/Instance.h"
#include "cdcWorld/InstanceManager.h"
#include "cdcWorld/stream.h"
#include "cdcWorld/StreamUnit.h"
#include "game/AI/EnemyUpdate.h"
#include "game/CinematicUpdate.h"
#include "game/dtp/objecttypes/npcintro.h"

// From retail: the routes, which one is used, the order of the nodes and what is done there (Patrol.h).
// Ours: how they get there, what interrupts them, and when they try again. Missing:
// * the routes for people who are alarmed, which are only remembered
// * other ways to move than walking, and what people say at nodes
// * whether somebody else is at an anchor already

using namespace cdc;

namespace {

constexpr float retryTime = 5.f, near = 0.3f * walkMetre;
constexpr float arrived = 2.5f * walkMetre; // the navigation mesh can end before a node

struct Patrol {
	PatrolState state;
	enum Phase : uint8_t { Go, Walking, Stopped, Done } phase = Go;
	bool startsOver = true; // with the first node of the route
	bool occupied = false, forever = false, blocked = false;
	float wait = 0.f, left = 0.f;
	uint32_t met = 0;
};
std::unordered_map<uint32_t, Patrol> patrols; // by id

const dtp::WaypointSet *find(const PatrolRoute& route) { // 0x625BD0
	const StreamUnit *unit = route.unit != PatrolRoute::none ? STREAM_GetStreamUnitWithID(route.unit) : nullptr;
	const auto *admd = unit && unit->IsLoaded() && unit->level ? unit->level->admdData : nullptr;
	return admd && admd->waypointSets && route.set < admd->numWaypointSets ? admd->waypointSets + route.set : nullptr;
}

const dtp::NpcRoute *ownRoute(const Instance& person) {
	const auto *intro = static_cast<const dtp::IntroDataNpc*>(person.introData);
	if (!intro || intro->type != dtp::IntroDataNpc::kType || intro->start != dtp::IntroDataNpc::Walks || !intro->route)
		return nullptr;
	return intro->route->set ? intro->route : nullptr;
}

bool isWell(const Instance& person) {
	const HealthSystem *health = HEALTH_Of(&person);
	return !(health && (health->IsDead() || health->IsUnconscious())) && person.animComponentV2 && !person.animComponentV2->HasFallen();
}

float away(const Instance& person, VectorArg place) {
	return std::hypot(place.x - person.position.x, place.y - person.position.y, place.z - person.position.z);
}

Vector goalOf(const dtp::WaypointSet& set, int32_t node) {
	OccupationPlace place;
	const auto& at = set.nodes[node];
	if (at.kind == dtp::WaypointNode::AtAnchor && at.atAnchor && OCCUPATION_GetArrival(*at.atAnchor, place))
		return place.position;
	return PATROL_Position(set, node);
}

struct Walker {
	Instance& person;
	Patrol& patrol;
	const dtp::WaypointSet& set;

	bool canReach(int32_t node) const { return std::isfinite(MOVEMENT_Distance(person.position, goalOf(set, node))); }

	void endOccupation() {
		if (patrol.occupied)
			OCCUPATION_End(person);
		patrol.occupied = false;
	}

	void goOn() {
		endOccupation();
		const int32_t next = PATROL_Next(set, patrol.state.node, patrol.state.direction, patrol.blocked, [&](int32_t node) { return canReach(node); });
		patrol.phase = next < 0 ? Patrol::Done : Patrol::Go;
		if (next >= 0 && next != patrol.state.node)
			patrol.state.node = next;
		else if (next >= 0)
			patrol.wait = retryTime; // nobody gets to the others now
	}

	void face(VectorArg direction) {
		const float length = std::hypot(direction.x, direction.y);
		if (length > 0.001f)
			MOVEMENT_TurnTo(&person, person.position + Vector {direction.x, direction.y, 0.f, 0.f} * (walkMetre / length));
	}

	void arrive() {
		const int32_t node = patrol.state.node;
		int8_t direction = patrol.state.direction;
		bool blocked = patrol.blocked;
		const int32_t next = PATROL_Next(set, node, direction, blocked, [&](int32_t node) { return canReach(node); });
		patrol.blocked = false;
		const auto& at = set.nodes[node];
		const uint32_t roll = 1 + std::min(uint32_t(AnimGraphRun::Random() * 100.f), 99u);
		PatrolStop stop = PATROL_StopAt(set, node, blocked, roll, AnimGraphRun::Random());
		if (stop.what == PatrolStop::Occupation) {
			const bool atAnchor = at.kind == dtp::WaypointNode::AtAnchor;
			if (!OCCUPATION_Begin(person, atAnchor ? at.atAnchor->list : *at.here, atAnchor ? at.atAnchor : nullptr, stop.seconds))
				stop = {};
			patrol.occupied = stop.what != PatrolStop::Nothing;
		}
		if (stop.what == PatrolStop::Nothing && next >= 0)
			return goOn();
		if (stop.what == PatrolStop::Look)
			face(Vector {at.look->point->position[0], at.look->point->position[1], 0.f, 0.f} + -person.position);
		else if (at.kind != dtp::WaypointNode::AtAnchor || stop.what != PatrolStop::Occupation)
			face(PATROL_Facing(set, node));
		patrol.phase = stop.what == PatrolStop::Nothing ? Patrol::Done : Patrol::Stopped;
		patrol.forever = stop.forever;
		patrol.left = stop.seconds;
	}

	void update(float seconds) {
		if ((patrol.wait -= seconds) > 0.f)
			return;
		patrol.wait = 0.f;
		switch (patrol.phase) {
		case Patrol::Go: {
			const Vector goal = goalOf(set, patrol.state.node);
			if (away(person, goal) <= near)
				return arrive();
			if (!canReach(patrol.state.node)) {
				patrol.blocked = true;
				const int32_t node = patrol.state.node;
				goOn();
				if (patrol.phase == Patrol::Done || patrol.state.node == node)
					patrol.phase = Patrol::Go, patrol.wait = retryTime; // a door can open
				return;
			}
			if (MOVEMENT_WalkTo(&person, goal))
				patrol.phase = Patrol::Walking;
			else
				patrol.wait = retryTime;
			return;
		}
		case Patrol::Walking:
			if (MOVEMENT_IsBusy(&person))
				return;
			if (away(person, goalOf(set, patrol.state.node)) <= arrived)
				return arrive();
			patrol.phase = Patrol::Go; // something else moved them
			patrol.wait = 1.f;
			return;
		case Patrol::Stopped:
			if (!patrol.forever && (patrol.left -= seconds) <= 0.f)
				goOn();
			return;
		case Patrol::Done:
			return;
		}
	}
};

// Somebody talks, or is in a cinematic. An occupation goes on meanwhile
void pause(Instance& person, Patrol& patrol) {
	if (patrol.phase == Patrol::Walking) {
		MOVEMENT_Stop(&person);
		patrol.phase = Patrol::Go;
	}
}

void alarm(Instance& person, Patrol& patrol) { // what they do now is up to EnemyUpdate
	if (patrol.occupied)
		OCCUPATION_End(person);
	patrol.occupied = false;
	patrol.phase = Patrol::Go;
}

void update(Instance& person, Patrol& patrol, float seconds) {
	const AiState mind = ENEMY_State(person.introUniqueID);
	if (mind != AiState::Calm && mind != AiState::CalmedDown)
		return alarm(person, patrol);
	// 0x792240
	const uint32_t later = uint32_t(PatrolSlot::CalmedDown);
	const uint32_t active = mind == AiState::CalmedDown && find(patrol.state.routes[later]) ? later : 0;
	const PatrolRoute& route = patrol.state.routes[active];
	const dtp::WaypointSet *set = find(route);
	int32_t first = route.node;
	if (!set)
		if (const dtp::NpcRoute *own = ownRoute(person))
			set = own->set, first = own->node;
	if (!set || !set->numNodes || !set->nodes)
		return;
	if (patrol.startsOver || active != patrol.state.active || patrol.state.node < 0 || uint32_t(patrol.state.node) >= set->numNodes) {
		if (patrol.phase == Patrol::Walking)
			MOVEMENT_Stop(&person);
		OCCUPATION_End(person); // also one that they had from the start
		patrol.occupied = patrol.startsOver = false;
		patrol.state.active = active;
		patrol.state.direction = 1;
		patrol.state.node = first >= 0 && uint32_t(first) < set->numNodes ? first : PATROL_Nearest(*set, person.position);
		patrol.phase = patrol.state.node < 0 ? Patrol::Done : Patrol::Go;
		patrol.wait = 0.f;
	}
	if (CINEMATIC_Moves(person.introUniqueID) || BARK_IsSayingLine(person.introUniqueID) || !MOVEMENT_IsFree(&person))
		return pause(person, patrol);
	Walker {person, patrol, *set}.update(seconds);
}

}

void PATROL_Assign(Instance *person, uint32_t slot, PatrolRoute route) {
	if (slot >= 4 || !person || person->objectFamilyId != 0x53 || !isWell(*person))
		return;
	if (!find(route)) {
		fprintf(stderr, "Patrol: person %x has no way, because unit %u has no route %u\n", person->introUniqueID, route.unit, route.set);
		return;
	}
	if (route.node < 0 && (slot == uint32_t(PatrolSlot::Calm) || slot == uint32_t(PatrolSlot::AlarmedOther)))
		route.node = 0;
	Patrol& patrol = patrols[person->introUniqueID];
	PatrolRoute& now = patrol.state.routes[slot];
	if (now.unit == route.unit && now.set == route.set)
		return;
	now = route;
	if (slot == patrol.state.active)
		patrol.startsOver = true;
	if (slot == 0)
		fprintf(stderr, "Patrol: person %x gets route %u of unit %u\n", person->introUniqueID, route.set, route.unit);
}

void PATROL_Update(float seconds) {
	static uint32_t frame = 0;
	if (seconds <= 0.f)
		return;
	frame++;
	for (Instance *person : InstanceManager::s_instances) {
		if (person->objectFamilyId != 0x53 || !isWell(*person))
			continue;
		auto it = patrols.find(person->introUniqueID);
		if (it == patrols.end()) {
			if (!ownRoute(*person))
				continue;
			it = patrols.try_emplace(person->introUniqueID).first;
			fprintf(stderr, "Patrol: person %x has a route from the start\n", person->introUniqueID);
		}
		it->second.met = frame;
		update(*person, it->second, seconds);
	}
	for (auto it = patrols.begin(); it != patrols.end();) // dead, or gone with the level
		it = it->second.met == frame ? std::next(it) : patrols.erase(it);
}

std::map<uint32_t, PatrolState> PATROL_Save() {
	std::map<uint32_t, PatrolState> to;
	for (auto& [id, patrol] : patrols)
		if (!patrol.startsOver)
			to.emplace(id, patrol.state);
		else
			to.emplace(id, PatrolState {{patrol.state.routes[0], patrol.state.routes[1], patrol.state.routes[2], patrol.state.routes[3]}});
	return to;
}

void PATROL_Restore(const std::map<uint32_t, PatrolState>& from) {
	patrols.clear();
	for (auto& [id, state] : from) {
		Patrol& patrol = patrols[id];
		patrol.state = state;
		patrol.startsOver = state.node < 0;
		if (Instance *person = Instance::Find(id); person && person->objectFamilyId == 0x53) {
			MOVEMENT_Stop(person);
			if (!patrol.startsOver)
				OCCUPATION_End(*person);
		}
	}
}
