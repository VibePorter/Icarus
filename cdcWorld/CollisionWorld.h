#pragma once
#include <cstdint>
#include "cdcCollide/Collide.h"

class Instance;

// Collision of everything that is loaded: the meshes of levels and the boxes, spheres and capsules
// of instances. Retail asks its scene, see 0x4C95F0.
//
// Missing: shapes of characters, convex hulls, instances without a drawn model, and the settings of
// single level meshes, which scripts and streaming change in retail.

struct CollisionQuery {
	enum Purpose : uint8_t { SIGHT, BEAM, MOVEMENT };
	Purpose purpose = SIGHT;
	const uint32_t *ignored = nullptr; // ids of instances
	uint32_t numIgnored = 0;
};

struct CollisionHit : cdc::CollideHit {
	uint32_t instance = 0; // id, or 0 for the level
};

// The first thing between the two points
bool COLLISION_Line(cdc::VectorArg from, cdc::VectorArg to, const CollisionQuery& query, CollisionHit& hit);

// Moves an upright body, which slides along what is in the way. Returns where it ends.
cdc::Vector COLLISION_Move(const cdc::CollideBody& body, cdc::VectorArg from, cdc::VectorArg delta);

// What such bodies stand on, straight below the point. Unlike for lines, all faces count that stop bodies.
bool COLLISION_Floor(cdc::VectorArg from, float depth, cdc::CollideHit& hit);
bool COLLISION_Fits(const cdc::CollideBody& body, cdc::VectorArg at);

// The shapes of instances are placed again at the next question. Call when they have moved.
void COLLISION_InstancesMoved();
