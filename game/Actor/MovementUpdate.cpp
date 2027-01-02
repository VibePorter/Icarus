#include <algorithm>
#include <cmath>
#include <cstdio>
#include <limits>
#include <map>
#include <memory>
#include <unordered_map>
#include <vector>
#include "MovementUpdate.h"
#include "HealthUpdate.h"
#include "PathFollower.h"
#include "cdcAnim/AnimComponentV2.h"
#include "cdcCollide/NavMesh.h"
#include "cdcCollide/Walk.h"
#include "cdcMath/VectorInlines.h"
#include "cdcWorld/CollisionWorld.h"
#include "cdcWorld/Instance.h"
#include "cdcWorld/InstncG2.h"
#include "cdcWorld/stream.h"
#include "cdcWorld/StreamUnit.h"

// What is ours, not retail's: how a path is found and followed, and all of falling over. Missing:
// * people do not avoid each other, and walk through closed doors
// * the animations for starting, stopping and turning, and all ways to move but calm walking and running
// * links between levels, and what the mesh says about doors, ladders and cover

using namespace cdc;

namespace {

constexpr float reach = 2.f * walkMetre; // how far an end of the way can be from the mesh
constexpr float personalSpace = 0.9f * walkMetre;

struct Mover {
	PathFollower follower;
	Vector placed {}; // where it was put last, to notice when something else moves it
};
std::unordered_map<uint32_t, Mover> movers; // by id

struct LoadedMesh {
	const void *source;
	std::unique_ptr<NavMesh> mesh; // null if it is malformed
	std::unique_ptr<NavMesh> open; // without the obstacles, if it is up to date
	uint32_t version = 0; // of the obstacles
};
std::map<uint32_t, LoadedMesh> meshes; // by unit. Copies, so they do not depend on what is loaded

std::map<uint32_t, NavObstacle> obstacles; // by object
uint32_t obstacleVersion = 0;

const NavMesh *meshOf(const StreamUnit& unit, bool throughObstacles) {
	const char *start = static_cast<const char*>(unit.level->navMesh), *end = static_cast<const char*>(unit.level->navMeshEnd);
	if (!start || end <= start)
		return nullptr;
	LoadedMesh& loaded = meshes[unit.StreamUnitID];
	if (loaded.source != start) {
		loaded = {start, std::make_unique<NavMesh>(), nullptr, 0};
		if (!NavMesh::Read(start, size_t(end - start), NavMesh::People, *loaded.mesh)) {
			fprintf(stderr, "Movement: the navigation mesh of level %u is malformed\n", unit.StreamUnitID);
			loaded.mesh = nullptr;
		}
	}
	if (!loaded.mesh || throughObstacles || obstacles.empty())
		return loaded.mesh.get();
	if (!loaded.open || loaded.version != obstacleVersion) {
		std::vector<NavObstacle> all;
		for (const auto& [object, obstacle] : obstacles)
			all.push_back(obstacle);
		loaded.open = std::make_unique<NavMesh>(loaded.mesh->Without(all));
		loaded.version = obstacleVersion;
	}
	return loaded.open.get();
}

bool findPath(VectorArg from, VectorArg to, std::vector<Vector>& path, bool throughObstacles = false) {
	bool any = false;
	for (StreamUnit& unit : StreamTracker)
		if (unit.IsLoaded())
			if (const NavMesh *mesh = meshOf(unit, throughObstacles)) {
				any = true;
				if (mesh->FindPath(from, to, reach, path))
					return true;
			}
	if (!any)
		fprintf(stderr, "Movement: no loaded level has a navigation mesh\n");
	return false;
}

bool isWell(const Instance *instance) {
	if (!instance || instance->objectFamilyId != 0x53 || !instance->animComponentV2)
		return false;
	const HealthSystem *health = HEALTH_Of(instance);
	return !(health && (health->IsDead() || health->IsUnconscious())) && !instance->animComponentV2->HasFallen();
}

bool canMove(const Instance *instance) {
	if (!isWell(instance))
		return false;
	if (instance->animComponentV2->ShowsMovement())
		return true;
	fprintf(stderr, "Movement: person %x is busy with an animation that is not standing\n", instance->introUniqueID);
	return false;
}

void place(Instance *instance, Mover& mover) {
	Vector at = mover.follower.position;
	// The mesh is a bit off the floor
	const uint32_t self = instance->introUniqueID;
	const float height = 0.4f * walkMetre;
	const Vector up {0.f, 0.f, height, 0.f};
	CollisionHit hit;
	if (COLLISION_Line(at + up, at + -up, {CollisionQuery::MOVEMENT, &self, 1}, hit) && hit.normal.z > walkMinNormal)
		at.z += height * (1.f - 2.f * hit.fraction);
	Vector3 position = instance->position;
	Euler rotation = instance->rotation;
	for (int i = 0; i < 3; i++)
		position.vec128[i] = at.vec128[i];
	rotation.z = mover.follower.yaw;
	G2Instance_Place(instance, position, rotation);
	mover.placed = at;
}

Mover& start(Instance *instance) {
	Mover& mover = movers[instance->introUniqueID];
	mover.follower.position = mover.placed = {instance->position.x, instance->position.y, instance->position.z, 0.f};
	mover.follower.yaw = instance->rotation.z;
	return mover;
}

}

bool MOVEMENT_WalkTo(Instance *instance, VectorArg target, bool runs) {
	if (!canMove(instance))
		return false;
	std::vector<Vector> path;
	if (!findPath(instance->position, target, path)) {
		fprintf(stderr, "Movement: person %x finds no way\n", instance->introUniqueID);
		return false;
	}
	float speed = runs ? instance->animComponentV2->ChooseWalk(true) : 0.f;
	if (!(speed > 0.f))
		speed = instance->animComponentV2->ChooseWalk();
	if (!(speed > 0.f)) {
		fprintf(stderr, "Movement: person %x has no animation for walking\n", instance->introUniqueID);
		return false;
	}
	start(instance).follower.Walk(std::move(path), speed);
	return true;
}

bool MOVEMENT_FindWay(VectorArg from, VectorArg to, std::vector<Vector>& path) {
	path.clear();
	if (!findPath(from, to, path))
		return false;
	path.insert(path.begin(), {from.x, from.y, from.z, 0.f});
	return true;
}

float MOVEMENT_Distance(VectorArg from, VectorArg to, bool throughObstacles) {
	std::vector<Vector> path;
	if (!findPath(from, to, path, throughObstacles))
		return std::numeric_limits<float>::infinity();
	float length = 0.f;
	Vector last = from;
	for (const Vector& point : path) {
		const Vector step = point + -last;
		length += std::sqrt(step.x * step.x + step.y * step.y + step.z * step.z);
		last = point;
	}
	return length;
}

void MOVEMENT_SetObstacle(uint32_t object, const NavObstacle& obstacle) {
	obstacles[object] = obstacle;
	obstacleVersion++;
}

void MOVEMENT_RemoveObstacle(uint32_t object) {
	if (obstacles.erase(object))
		obstacleVersion++;
}

bool MOVEMENT_TurnTo(Instance *instance, VectorArg target) {
	if (!canMove(instance))
		return false;
	Mover& mover = start(instance);
	mover.follower.Turn(PathFollower::YawTo(target + -instance->position, mover.follower.yaw));
	return true;
}

void MOVEMENT_Stop(Instance *instance) {
	if (!instance || !movers.erase(instance->introUniqueID))
		return;
	if (instance->animComponentV2)
		instance->animComponentV2->Walk(false);
}

bool MOVEMENT_IsFree(const Instance *instance) {
	return isWell(instance) && instance->animComponentV2->ShowsMovement();
}

bool MOVEMENT_IsBusy(const Instance *instance) {
	return instance && movers.count(instance->introUniqueID);
}

void MOVEMENT_Fall(Instance *instance, bool knockedOut) {
	if (!instance || !instance->animComponentV2)
		return;
	MOVEMENT_Stop(instance);
	// Backwards if there is room, else to another side
	const float yaw = instance->rotation.z;
	const Vector front {std::sin(yaw), -std::cos(yaw), 0.f, 0.f}, side {front.y, -front.x, 0.f, 0.f};
	const Vector directions[] {-front, front, side, -side};
	const uint32_t self = instance->introUniqueID;
	const Vector from = instance->position + Vector {0.f, 0.f, 0.5f * walkMetre, 0.f};
	Vector chosen = directions[0];
	for (VectorArg direction : directions) {
		CollisionHit hit;
		if (!COLLISION_Line(from, from + direction * (1.8f * walkMetre), {CollisionQuery::MOVEMENT, &self, 1}, hit)) {
			chosen = direction;
			break;
		}
	}
	instance->animComponentV2->Fall(chosen.x, chosen.y, knockedOut);
}

void MOVEMENT_Update(bool hasPlayer, VectorArg feet, float seconds) {
	if (seconds <= 0.f)
		return;
	for (auto it = movers.begin(); it != movers.end();) {
		Instance *instance = Instance::Find(it->first);
		Mover& mover = it->second;
		const Vector moved = instance ? instance->position + -mover.placed : Vector {};
		// A cinematic, script or graph that moves somebody ends their way
		const bool over = !instance || !instance->animComponentV2 || !mover.follower.IsBusy() ||
			!instance->animComponentV2->ShowsMovement() || std::fabs(moved.x) + std::fabs(moved.y) + std::fabs(moved.z) > 1.f;
		if (over) {
			if (instance && instance->animComponentV2)
				instance->animComponentV2->Walk(false);
			it = movers.erase(it);
			continue;
		}
		bool blocked = false;
		if (hasPlayer) {
			const Vector to = feet + -mover.follower.position, ahead = mover.follower.Ahead();
			blocked = std::hypot(to.x, to.y) < personalSpace && std::fabs(to.z) < 2.f * walkMetre && to.x * ahead.x + to.y * ahead.y > 0.f;
		}
		mover.follower.Update(seconds, blocked);
		instance->animComponentV2->Walk(mover.follower.IsWalking());
		place(instance, mover);
		++it;
	}
	for (auto it = meshes.begin(); it != meshes.end();) {
		const StreamUnit *unit = STREAM_GetStreamUnitWithID(it->first);
		it = unit && unit->IsLoaded() ? std::next(it) : meshes.erase(it);
	}
}
