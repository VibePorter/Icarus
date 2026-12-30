#pragma once
#include <cstdint>

namespace dtp {

struct AnimGraphNode {
	enum NodeTypeEnum : uint32_t {
		NodeTypeEnum_AnimNode = 0x0000,
		NodeTypeEnum_EmbeddedPipe = 0x0001,
		NodeTypeEnum_EmbeddedState = 0x0002,
		NodeTypeEnum_CustomNode = 0x0003,
		NodeTypeEnum_Comment = 0x0004
	};

	struct Node {
		uint32_t dword0;
		NodeTypeEnum type4;
		void *data;
		void *namedNodeData;
		uint32_t dword10;
	};

	struct Edge {
		uint32_t srcNodeIndex;
		uint32_t srcNodeOutputIndex;
		uint32_t dstNodeIndex;
		uint32_t dstNodeInputIndex;
		uint32_t dword10;
		uint32_t dword14;
	};

	// Where the value of an input comes from if nothing is wired to it
	struct Binding {
		enum Type : uint32_t { None = 0, Number = 1, Vector = 2, Bones = 4, Bool = 7 };
		uint32_t type;
		uint32_t value; // the number of a variable, 0 for a constant
		uint32_t constant[4]; // for a bone set its number in the object
	};

	uint32_t numNodes;
	uint32_t numEdges;
	uint32_t numInputs;
	uint32_t numOutputs;
	Node *nodes;
	Edge *edges;
	const Binding *bindings; // 18, one for each input, or null
};

static_assert(sizeof(void*) != 4 || sizeof(AnimGraphNode) == 0x1C);
static_assert(sizeof(void*) != 4 || sizeof(AnimGraphNode::Node) == 0x14);
static_assert(sizeof(AnimGraphNode::Binding) == 0x18);

}
