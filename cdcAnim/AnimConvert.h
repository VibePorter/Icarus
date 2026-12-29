#pragma once
#include <cstddef>
#include <cstdint>
#include <memory>
#include <unordered_map>
#include <utility>
#include <vector>
#include "cdc/dtp/animnodes/fragment.h"
#include "cdc/dtp/animationpipelinegraph.h"
#include "cdc/dtp/animationstategraph.h"

namespace cdc {

struct AnimFragment;
struct SectionRecord;

// Fills `out` from a serialized fragment. Its tables stay in the payload, which must
// outlive it. Walks the tables like AnimFragmentNode does and returns false, leaving
// `out` untouched, if that would leave the section or exceed the decoders.
bool convertAnimFragment(const SectionRecord& record, uint32_t section, AnimFragment& out);

// Animation state graphs with native pointers, and the pipelines and fragment nodes they
// refer to. Shared graphs stay shared, and they may refer to each other. Text, triggers
// and data of unknown layout stay in the payload, which must outlive this:
// * the data of states that are neither a pipeline nor a state graph
// * the data of embedded pipeline and state nodes, which nothing reads yet
// * transition conditions and the data of nodes other than fragments
class AnimGraphStorage {
	struct StateGraph {
		dtp::AnimStateGraph graph {};
		std::vector<dtp::AnimStateGraph::State> states;
		std::vector<dtp::AnimStateGraph::Edge> edges;
		std::vector<std::vector<dtp::AnimStateGraph::Edge::ConditionalAndGroup>> groups;
	};
	struct Pipeline {
		dtp::AnimGraphNode graph {};
		std::vector<dtp::AnimGraphNode::Node> nodes;
		std::vector<dtp::AnimGraphNode::Edge> edges;
	};
	std::unordered_map<uintptr_t, std::unique_ptr<StateGraph>> stateGraphs; // by serialized address
	std::unordered_map<uintptr_t, std::unique_ptr<Pipeline>> pipelines;
	std::unordered_map<uintptr_t, std::unique_ptr<dtp::FragmentNode>> fragments;
	std::vector<std::pair<uintptr_t, StateGraph*>> pending;
	bool failed = false;

	dtp::AnimStateGraph *request(uintptr_t address);
	bool stateGraph(const SectionRecord& record, uintptr_t address, StateGraph& native);
	bool pipeline(const SectionRecord& record, uintptr_t address, dtp::AnimGraphNode *&result);
	bool fragment(const SectionRecord& record, uintptr_t address, dtp::FragmentNode *&result);
public:
	// Returns false if a block leaves its section or required data is missing. The storage
	// is of no use after that.
	bool convert(const SectionRecord& record, uintptr_t address, dtp::AnimStateGraph *&result);
};

}
