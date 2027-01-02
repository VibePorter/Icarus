#pragma once
#include <cstdint>
#include "cdcCollide/Collide.h"
#include "cdcCollide/Walk.h"

// Collision of everything that is loaded: the meshes of levels, the shapes of instances, and the bodies of
// people. Retail asks its scene, see 0x4C95F0.
//
// Missing: instances without a drawn model, and the settings of single level meshes, which scripts and
// streaming change in retail. People never crouch or die here, so their bodies stay as they are.

class Instance;

struct CollisionQuery {
	enum Purpose : uint8_t { SIGHT, BEAM, MOVEMENT };
	Purpose purpose = SIGHT;
	const uint32_t *ignored = nullptr; // ids of instances
	uint32_t numIgnored = 0;
};

struct CollisionHit : cdc::CollideHit {
	static constexpr uint32_t noSegment = ~0u; // for the bodies of people, which are not part of the model
	uint32_t instance = 0; // id, or 0 for the level
	uint32_t segment = noSegment;
};

// The first thing between the two points
bool COLLISION_Line(cdc::VectorArg from, cdc::VectorArg to, const CollisionQuery& query, CollisionHit& hit);

// Moves an upright body, which slides along what is in the way. Returns where it ends.
cdc::Vector COLLISION_Move(const cdc::CollideBody& body, cdc::VectorArg from, cdc::VectorArg delta);

// What such bodies stand on, straight below the point. Unlike for lines, all faces count that stop bodies.
bool COLLISION_Floor(cdc::VectorArg from, float depth, CollisionHit& hit);
bool COLLISION_Fits(const cdc::CollideBody& body, cdc::VectorArg at);

// Owned geometry for an independently rotating physics body. The caller keeps
// these arrays across narrowphase; the next world query cannot invalidate them.
// This is an adapter to Icarus's scene, not retail's broadphase implementation.
struct CollisionBodyGeometry {
    struct Triangle { cdc::CollideTriangle face; uint32_t instance, segment; };
    struct Shape { cdc::CollideShape shape; uint32_t instance, segment; };
    std::vector<Triangle> triangles;
    std::vector<Shape> shapes;
};
void COLLISION_BodyGeometry(cdc::VectorArg min, cdc::VectorArg max,
    const CollisionQuery& query, CollisionBodyGeometry& out); // MOVEMENT queries only

// The box around all shapes of an instance that stop bodies, turned like its model. False if there are none
bool COLLISION_Box(const Instance& instance, cdc::CollideShape& box);

// The shapes of instances are placed again at the next question. Call when they have moved.
void COLLISION_InstancesMoved();

// All that is loaded, for one who walks. Remembers what he stands on, so that it can carry him.
class CollisionWalkSpace final : public cdc::WalkSpace {
public:
	cdc::Vector move(const cdc::CollideBody& body, cdc::VectorArg from, cdc::VectorArg delta) override;
	bool floor(cdc::VectorArg from, float depth, cdc::CollideHit& hit) override;
	bool fits(const cdc::CollideBody& body, cdc::VectorArg at) override;
	cdc::Vector carried(cdc::VectorArg feet, float seconds) override; // 0x782F40
	void stands(cdc::VectorArg feet, float depth) override;

private:
	uint32_t instance = 0, segment = 0;
	cdc::Matrix matrix {}; // of the segment, back then
};
