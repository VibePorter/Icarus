#pragma once
#include <cstddef>
#include <cstdint>
#include <vector>
#include "cdcMath/Math.h"

namespace cdc {

// Something that stands in the way for a while, for example a locked door: an upright box
struct NavObstacle {
	float corner[4][2]; // counterclockwise from above
	float bottom, top;

	// Around a box of a model: `scale` makes it larger from its middle, then it is moved by `offset`. Both
	// in the axes of the model. False if it has no area. 0x709C40
	static bool Make(VectorArg min, VectorArg max, const float (&scale)[3], const float (&offset)[3], MatrixArg place, NavObstacle& out);
};

// Where people can walk in a level: convex areas that share edges. Retail made it with NavPower
// (its data is version 2, and that of a graph version 0x1C) and searches it with the library.
// The areas keep the distance of `radius` to walls already. This has a copy of the data, and how it
// finds paths is our own.
class NavMesh {
public:
	enum Layer : uint32_t { People = 1 }; // the others are for larger bodies. A level has some of them

	struct Edge {
		float corner[3]; // it goes from here to the corner of the next one, counterclockwise from above
		int32_t neighbour; // area behind it, -1 for none
	};
	struct Area {
		uint32_t first, count; // edges
		float centre[3];
		float normal[3];
	};

	// From the section of a level, which starts with a word before the image. False if it is malformed.
	// Without the layer it takes the one for the smallest bodies.
	static bool Read(const void *section, size_t size, uint32_t layer, NavMesh& out);

	uint32_t layer = 0;
	float radius = 0.f;
	std::vector<Area> areas;
	std::vector<Edge> edges;

	// The area that a point is on, or the nearest one no more than `reach` to the side. -1 without.
	// `on` is the point there.
	int32_t Find(VectorArg point, float reach, Vector *on = nullptr) const;
	// A short way over the floor, with both ends. False if there is none, or an end is not on the mesh
	bool FindPath(VectorArg from, VectorArg to, float reach, std::vector<Vector>& path) const;
	// A mesh with holes where the obstacles are, which also keep the distance of `radius`
	NavMesh Without(const std::vector<NavObstacle>& obstacles) const;

private:
	float HeightAt(const Area& area, float x, float y) const;
	std::vector<uint32_t> Corridor(uint32_t from, uint32_t to, VectorArg start, VectorArg goal) const; // edges to cross
};

}
