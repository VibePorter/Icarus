#pragma once
#include <cmath>
#include <cstdint>
#include <vector>
#include "CollisionMesh.h"

// Questions about collision geometry, without engine dependencies. Lines follow retail (0x499B80,
// 0x48F920). Moving a body is not a port, retail has a general solver for contacts.
// Faces have one side: they stop what comes from the front.
namespace cdc {

struct CollideHit {
	float fraction = 1.f; // of the way. Only closer hits replace it
	Vector normal {}; // length one, against the line
	const CollisionFace *face = nullptr; // null if it hit a shape
};

// A box or capsule of an object, in the world. Spheres are capsules without length.
struct CollideShape {
	Vector center;
	Vector axes[3]; // at right angles, of length one
	float half[3]; // sizes of a box. For capsules the third is half the length, without the caps
	float radius; // 0 for boxes
};

struct CollideTriangle {
	Vector vertices[3];
	// Owned metadata: no pointer into a streamed collision resource.
	// 0x493410 selects capsule edge tests using bits 3..5 of the face flags.
	uint8_t flags = 0x38; // synthetic triangles enable all three edges
	uint8_t surface = 0;
};

struct CollideContactPoint {
    Vector position {}, normal {};
    float separation = 0.f;
    uint8_t surface = 0;
};
// Retail 0x493410 / 0x493BF0: capsule segment against one terrain face.
// Outputs at most two points; degenerate segments use the sphere path.
uint32_t CollideCapsuleSegmentContacts(VectorArg start, VectorArg end, float radius,
    const CollideTriangle& face, bool oneSided, CollideContactPoint *out, uint32_t capacity);

// An upright capsule, which stands on its position
struct CollideBody {
	float radius;
	float height; // with the caps
};

// The origin is that of the level, which its meshes are relative to
bool CollideLine(const CollisionMeshInstance& instance, VectorArg origin, VectorArg from, VectorArg to, uint8_t mask, CollideHit& hit);
bool CollideLine(const CollideShape& shape, VectorArg from, VectorArg to, CollideHit& hit); // not if it starts inside
bool CollideLine(const CollideTriangle& triangle, VectorArg from, VectorArg to, CollideHit& hit);

// Adds what is close to the box in the world
void CollideGather(const CollisionMeshInstance& instance, VectorArg origin, VectorArg min, VectorArg max, uint8_t mask, std::vector<CollideTriangle>& out);
bool CollideNear(const CollideShape& shape, VectorArg min, VectorArg max);
void CollideAddBox(const CollideShape& box, std::vector<CollideTriangle>& out);
// The faces of the smallest convex shape around the points, in no order. False if there is none, as for
// points in a plane, or if one of them is no number.
constexpr uint32_t collideMaxHullPoints = 512;
bool CollideAddHull(const std::vector<Vector>& points, std::vector<CollideTriangle>& out);

// Boxes in the world around shapes, to skip what a line does not get close to
struct CollideBounds {
	Vector min {INFINITY, INFINITY, INFINITY, 0.f}, max {-INFINITY, -INFINITY, -INFINITY, 0.f};
	void add(VectorArg point);
	void add(const CollideShape& shape);
	bool touches(VectorArg low, VectorArg high) const;
	bool touches(VectorArg from, VectorArg to, float fraction) const; // the line, up to there
};

// Moves in short steps and pushes the body out of what it touches, so it slides along. Returns the
// new position. A body that does not fit where it starts moves freely, but its middle does
// not get through walls. What it is far inside of does not hold it back.
constexpr float collideMaxDistance = 256.f; // in radii, of one move
Vector CollideMove(const CollideBody& body, VectorArg from, VectorArg delta,
	const std::vector<CollideTriangle>& triangles, const std::vector<CollideShape>& capsules);

// Whether there is room for the body. It may touch things.
bool CollideFits(const CollideBody& body, VectorArg at,
	const std::vector<CollideTriangle>& triangles, const std::vector<CollideShape>& capsules);

}
