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
#include "cdc/dtp/animation.h"
#include "cdc/dtp/animgamedata.h"
#include "cdc/dtp/npcmovement.h"
#include "cdc/dtp/animgraphcommon.h"
#include "cdcAnim/AnimFragment.h"

namespace cdc {

struct AnimFragment;
struct SectionRecord;

// Fills `out` from a serialized fragment. Its tables stay in the payload, which must
// outlive it. Walks the tables like AnimFragmentNode does and returns false, leaving
// `out` untouched, if that would leave the section or exceed the decoders.
bool convertAnimFragment(const SectionRecord& record, uint32_t section, AnimFragment& out);

// The bone sets of an object by number, null for those it does not have. See BoneSet_GetWeight.
struct BoneSets {
	static constexpr uint32_t count = 256; // not from retail, which has the number in a global file
	std::vector<const BoneSet*> table; // empty without any, otherwise as long as `count`
	std::vector<std::vector<BoneSet>> lists;
};
uint32_t countBones(const SectionRecord& record, uintptr_t model); // serialized, 0 if that is unusable
// From the ranges of bones in the base data of an object. False if they are malformed. On both widths.
// `numBones` limits them. x86 uses data of other resources in place without knowing its size, as elsewhere.
bool convertBoneSets(const SectionRecord& record, uintptr_t base, uint32_t numBones, BoneSets& out);

// Animation state graphs with native pointers, and the pipelines and fragment nodes they
// refer to, also the ones embedded in pipeline nodes. Shared graphs stay shared, and they may
// refer to each other. Text, triggers and data of unknown layout stay in the payload, which
// must outlive this:
// * the data of transient and exit states, which is checked to have the number of a trigger
// * the parameters of conditions of types 5 and up, except 0xB, and the data of nodes other than
//   fragments. The data of AutoHosted nodes is checked to have its first word
class AnimGraphStorage {
	struct StateGraph {
		dtp::AnimStateGraph graph {};
		std::vector<dtp::AnimStateGraph::State> states;
		std::vector<dtp::AnimStateGraph::Edge> edges;
		std::vector<std::vector<dtp::AnimStateGraph::Edge::ConditionalAndGroup>> groups;
		std::vector<std::unique_ptr<dtp::TransitionCondition[]>> conditions;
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
	std::vector<std::unique_ptr<dtp::GameValue>> values;
	std::vector<std::unique_ptr<dtp::ConditionArg[]>> arguments;
	std::vector<std::unique_ptr<dtp::NpcMovement>> movements;
	std::vector<std::unique_ptr<dtp::MovementSet[]>> movementSets;
	std::vector<std::vector<dtp::MovementLoop>> movementLoops;
	std::vector<std::vector<dtp::MovementAnim>> movementDirections;
	void loops(const SectionRecord& record, const struct SectionBlock& set, dtp::MovementSet& out);
	std::vector<std::unique_ptr<dtp::AnimLibrary>> libraries;
	std::vector<std::unique_ptr<dtp::AnimRandomSet[]>> sets;
	std::vector<std::unique_ptr<dtp::AnimRandomEntry[]>> setEntries;
	std::vector<std::unique_ptr<dtp::AnimDelays>> delayTables;
	std::vector<std::unique_ptr<dtp::AnimIdle>> idles;
	uint32_t pipelineDepth = 0; // embedded pipelines are converted recursively
	bool failed = false;

	dtp::AnimStateGraph *request(uintptr_t address);
	bool stateGraph(const SectionRecord& record, uintptr_t address, StateGraph& native);
	bool pipeline(const SectionRecord& record, uintptr_t address, dtp::AnimGraphNode *&result);
	bool fragment(const SectionRecord& record, uintptr_t address, dtp::FragmentNode *&result);
	bool condition(const SectionRecord& record, uintptr_t address, dtp::TransitionCondition& result);
public:
	// Returns false if a block leaves its section or required data is missing. The storage
	// is of no use after that.
	bool convert(const SectionRecord& record, uintptr_t address, dtp::AnimStateGraph *&result);
	// The data of an object that an NPC moves by. Null if it does not look like that, the data of
	// other objects has other layouts.
	const dtp::NpcMovement *movement(const SectionRecord& record, uintptr_t address);
	// The list of animations at `address`. Its entries stay in the payload. Null if malformed.
	const dtp::AnimLibrary *library(const SectionRecord& record, uintptr_t address);
	// The random sets of an object, null if malformed
	const dtp::AnimRandomSet *randomSets(const SectionRecord& record, uintptr_t address, uint32_t count);
	// Of the tune data of an object, null if it is of another family or malformed
	const dtp::AnimDelays *delays(const SectionRecord& record, uintptr_t tuneData);
	const dtp::AnimIdle *idle(const SectionRecord& record, uintptr_t tuneData);
};

}
