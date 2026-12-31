#pragma once
#include <functional>
#include <vector>
#include "cdcMath/Math.h"

namespace cdc {

struct ModelData;

struct MeshTriangle {
	Vector position[3]; // in the space of the model
	float uv[3][2];
};

// The triangles of the primitive groups that are wanted, from the first level of detail that has any. They need a
// position and a first texture coordinate in one of the formats known here, others are left out.
// Bones aren't applied. Needs the vertices and indices that the mesh was made from.
std::vector<MeshTriangle> MeshTriangles(const ModelData& mesh, const std::function<bool(uint32_t group)>& wanted);

}
