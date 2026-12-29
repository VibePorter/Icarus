#pragma once
#include <cstdint>
#include "cdcMath/Math.h"

namespace cdc { class Mesh; }

struct StreamUnitPortal;

// The layout is the serialized one on x86 only. Elsewhere LevelConvert.h fills it.
struct Terrain {
	uint16_t word0;
	uint16_t num_signalConnections;
	StreamUnitPortal *signalConnections;
	uint32_t countWaterSurfaces;
	void **pptrC;
	void *ptr10;
	uint32_t numMatricesAndCDLinks;
	cdc::Matrix *matricesAndCDLinks;
	uint32_t numCollisionData;
	cdc::Mesh *collisionData;
};

static_assert(sizeof(void*) != 4 || sizeof(Terrain) == 0x24);
