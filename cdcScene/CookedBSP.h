#pragma once
#include <cstdint>
#include "cdcRender/Culling/BasicPrimitives.h"

namespace cdc {

struct CookedBSP {
	static constexpr uint32_t kLeaf = uint32_t(-1); // as nodeIndex
	static constexpr uint32_t kNoCell = uint32_t(-2); // as cellIndex

	// Serialized layout. The original replaces nodeIndex with a pointer, which only fits on x86.
	struct Node {
		struct NodeOrLeaf {
			uint32_t nodeIndex;
			uint32_t cellIndex;
		};
		CullingPlane m_plane;
		NodeOrLeaf m_front; // positive side
		NodeOrLeaf m_back; // negative side and along plane
	};
	uint32_t m_numNodes = 0;
	Node const *m_pNodes = nullptr;

	void Init(uint32_t numBSPNodes, void const *pBSPData);
};

uint32_t GetCellFromPoint(CookedBSP& bsp, Vector3Arg point);

}
