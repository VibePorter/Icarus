#include "CookedBSP.h"
#include "cdcRender/Culling/BasicPrimitives_inlines.h"

namespace cdc {

static_assert(sizeof(CookedBSP::Node) == 0x20);

void CookedBSP::Init(uint32_t numBSPNodes, void const *pBSPData) {
	m_numNodes = numBSPNodes;
	m_pNodes = (Node const*) pBSPData;
}

uint32_t GetCellFromPoint(CookedBSP& bsp, Vector3Arg point) {
	CookedBSP::Node const *n = bsp.m_pNodes;
	while (true) {
		CookedBSP::Node::NodeOrLeaf const& child = InFront(n->m_plane, point)
			? n->m_front
			: n->m_back;
		if (child.nodeIndex == CookedBSP::kLeaf) {
			if (child.cellIndex >> 31 & 1)
				return uint32_t(-1);
			return child.cellIndex;
		}
		if (child.cellIndex == CookedBSP::kNoCell)
			return uint32_t(-1);
		n = &bsp.m_pNodes[child.nodeIndex];
	};
}

}
