#pragma once
#include <cstdint>
#include "cdcMath/Math.h"

namespace cdc {
struct CollisionMesh;
struct CollisionMeshInstance;
}

struct StreamUnitPortal;

// The layout is the serialized one on x86 only. Elsewhere LevelConvert.h fills it.
struct Terrain {
	uint16_t word0;
	uint16_t num_signalConnections;
	StreamUnitPortal *signalConnections;
	uint32_t countWaterSurfaces;
	void **pptrC;
	void *ptr10;
	uint32_t numMeshInstances; // 14, see cdcCollide/CollisionMesh.h
	cdc::CollisionMeshInstance *meshInstances;
	uint32_t numMeshes; // 1C
	cdc::CollisionMesh *meshes;
};

static_assert(sizeof(void*) != 4 || sizeof(Terrain) == 0x24);
