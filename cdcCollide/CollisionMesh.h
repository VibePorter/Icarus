#pragma once
#include <cstddef>
#include <cstdint>
#include "cdcMath/Math.h"

// Collision geometry of levels. Faces, nodes and vertices are used where they were loaded. Mesh and
// MeshInstance contain pointers, so their layout is the serialized one on x86 only. Elsewhere
// LevelConvert.cpp fills them.
namespace cdc {

struct CollisionFace {
	uint16_t vertices[3];
	uint8_t flags; // 6
	uint8_t mask; // 7
	uint16_t word8;
	uint8_t surface; // A, a number for its material. 0x761DDE
	uint8_t padB; // missing after the last face

	enum : uint8_t { NO_LINES = 0x40 }; // in flags. The lower bits seem to describe the edges
	enum : uint8_t { BLOCKS = 1, BLOCKS_2 = 2 }; // in mask. Movement and sight ask for the first one
};
static_assert(sizeof(CollisionFace) == 12);

struct CollisionNode {
	float min[3];
	float max[3];
	uint16_t index; // 18, first face of a leaf. Otherwise the distance to the second child, the first one follows
	uint8_t numFaces; // 1A, zero if it has children
	uint8_t pad1B; // missing after the last node
};
static_assert(sizeof(CollisionNode) == 28);

struct CollisionMesh {
	Vector min; // 0
	Vector max; // 10
	const float (*vertices)[3]; // 20
	const CollisionFace *faces; // 24
	const CollisionNode *nodes; // 28
	uint32_t numNodes; // 2C
	uint32_t numFaces; // 30
	uint32_t numVertices; // 34
	uint32_t dword38;
	uint32_t dword3C;
	uint16_t vertexFormat; // 40, always 1. 0 would be 16 bit integers
	uint16_t depth; // 42, of the tree
};
static_assert(sizeof(void*) != 4 || sizeof(CollisionMesh) == 0x44);

struct CollisionMeshInstance {
	Matrix matrix; // 0
	Vector position; // 40, relative to the origin of the level
	Vector min; // 50, relative to the position
	Vector max; // 60
	uint32_t owner; // 70, a pointer at run time in retail
	CollisionMesh *mesh; // 74
	uint16_t flags; // 78, always 0 in files. 2: turned by the matrix, 1: and mirrored
	uint8_t pad7A[6]; // missing after the last instance
};
static_assert(sizeof(void*) != 4 || sizeof(CollisionMeshInstance) == 0x80);
static_assert(sizeof(void*) != 4 || offsetof(CollisionMeshInstance, mesh) == 0x74);

}
