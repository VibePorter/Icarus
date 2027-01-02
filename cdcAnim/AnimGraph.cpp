#include <cstdio>
#include <cstring>
#include "AnimGraph.h"
#include "AnimConvert.h"
#include "cdc/dtp/animation.h"
#include "cdc/dtp/animgamedata.h"
#include "cdc/dtp/animationpipelinegraph.h"
#include "cdc/dtp/animationstategraph.h"
#include "cdc/dtp/animgraphcommon.h"
#include "cdc/dtp/animnodes/fragment.h"
#include "cdc/dtp/npcmovement.h"
#include "cdc/dtp/objectbasedata.h"
#include "cdcScript/Skipped.h"
#include "cdcWorld/Object.h"

namespace cdc {
namespace {

using dtp::AnimGraphNode;
using dtp::AnimStateGraph;

constexpr uint32_t outside = ~0u; // the node index of the inputs and outputs of a pipeline

// The wires into a node, which the inputs of a graph inside it lead to
struct Inputs {
	const AnimGraphNode *pipeline;
	uint32_t node;
	const Inputs *outer; // of the pipeline itself
};

struct Walk {
	const dtp::ObjectBaseData& data;
	const AnimConditionCheck check;
	const AnimGraphChoice standing;
	uint32_t steps = 0;

	// Graphs can refer to each other in circles
	bool step(uint32_t depth) { return depth < 64 && ++steps < 2000; }

	// 0x46549E, 0x4654E1. Nothing sets the variables of animations here: there is no AI that walks or acts,
	// and unset ones are zero (0x45D770). Numbers from 0x86 come from elsewhere (0x45D8C0).
	static int compare(const dtp::TransitionCondition& condition) {
		if (condition.variable >= 0x86) {
			reportSkipped<"a condition on a global animation variable">();
			return -1;
		}
		if (condition.type == 4) // whether the variable is set
			return 0;
		switch (condition.comparison) {
		case 0: return 0.f < condition.compare;
		case 1: return 0.f <= condition.compare;
		case 2: return 0.f == condition.compare;
		case 3: return 0.f >= condition.compare;
		case 4: return 0.f > condition.compare;
		default: return 0; // 0x465320 has no other
		}
	}

	bool holds(const AnimStateGraph::Edge& edge) const {
		for (uint32_t g = 0; g < edge.NumConditionGroups2C; ++g) {
			const auto& group = edge.conditionGroups28[g];
			bool all = true;
			for (uint32_t i = 0; all && i < group.count4; ++i) {
				const int result = group.cond[i].type == 3 || group.cond[i].type == 4 ? compare(group.cond[i]) : check(group.cond[i]);
				all = result >= 0 && (result != 0) != (group.cond[i].negate != 0);
			}
			if (all)
				return true;
		}
		return !edge.NumConditionGroups2C;
	}

	// `ref` is the graph of the object or the hosted one that is running, with its settings
	AnimGraphChoice states(const AnimStateGraph *graph, const dtp::AnimGraphRootRef& ref, const Inputs *inputs, uint32_t depth) {
		if (!graph || !step(depth) || graph->primaryOutputIndex >= graph->numStates)
			return {};
		uint32_t current = graph->primaryOutputIndex;
		for (uint32_t passed = 0; graph->states[current].type4 == AnimStateGraph::AnimPipeOrStateGraph_TransientState; ++passed) {
			const AnimStateGraph::Edge *taken = nullptr;
			for (uint32_t i = 0; !taken && i < graph->numEdges; ++i) {
				const auto& edge = graph->edges[i];
				if (edge.fromIndex == current && edge.toIndex < graph->numStates && edge.enabled_maybe8 &&
					!edge.trigger_maybe10 && holds(edge))
					taken = &edge;
			}
			if (!taken || passed == graph->numStates) {
				reportSkipped<"an animation state with a condition that is unknown">();
				return {};
			}
			current = taken->toIndex;
		}
		const auto& state = graph->states[current];
		switch (state.type4) {
		case AnimStateGraph::AnimPipeOrStateGraph_AnimPipe:
			return pipeline(static_cast<const AnimGraphNode*>(state.data), ref, inputs, depth + 1);
		case AnimStateGraph::AnimPipeOrStateGraph_StateGraph:
			return states(static_cast<const AnimStateGraph*>(state.data), ref, inputs, depth + 1);
		case AnimStateGraph::AnimPipeOrStateGraph_Empty:
			return {};
		default:
			reportSkipped<"a kind of animation state">();
			return {};
		}
	}

	// What is connected to an input of a node, or to the output of the pipeline
	AnimGraphChoice wired(const AnimGraphNode *graph, uint32_t node, uint32_t input, const dtp::AnimGraphRootRef& ref,
		const Inputs *inputs, uint32_t depth) {
		if (!step(depth))
			return {};
		for (uint32_t i = 0; i < graph->numEdges; ++i) {
			const auto& edge = graph->edges[i];
			if (edge.dstNodeIndex != node || edge.dstNodeInputIndex != input)
				continue;
			if (edge.srcNodeIndex == outside) // an input of the pipeline
				return inputs ? wired(inputs->pipeline, inputs->node, edge.srcNodeOutputIndex, ref, inputs->outer, depth + 1) :
					AnimGraphChoice {};
			if (edge.srcNodeIndex < graph->numNodes)
				return output(graph, edge.srcNodeIndex, ref, inputs, depth + 1);
		}
		return {};
	}

	AnimGraphChoice pipeline(const AnimGraphNode *graph, const dtp::AnimGraphRootRef& ref, const Inputs *inputs, uint32_t depth) {
		return graph ? wired(graph, outside, 0, ref, inputs, depth) : AnimGraphChoice {};
	}

	// The settings of the running graph, null if the offset leaves them
	const uint8_t *setting(const dtp::AnimGraphRootRef& ref, uint32_t offset, uint32_t size) const {
		if (!ref.ext)
			return nullptr;
#ifdef ICARUS_NATIVE_RESOURCES
		if (offset > ref.extSize || size > ref.extSize - offset)
			return nullptr;
#endif
		return reinterpret_cast<const uint8_t*>(ref.ext) + offset;
	}

	AnimGraphChoice output(const AnimGraphNode *graph, uint32_t index, const dtp::AnimGraphRootRef& ref,
		const Inputs *inputs, uint32_t depth) {
		const auto& node = graph->nodes[index];
		const Inputs inner {graph, index, inputs};
		if (node.type4 == AnimGraphNode::NodeTypeEnum_EmbeddedPipe)
			return pipeline(static_cast<const AnimGraphNode*>(node.data), ref, &inner, depth + 1);
		if (node.type4 == AnimGraphNode::NodeTypeEnum_EmbeddedState)
			return states(static_cast<const AnimStateGraph*>(node.data), ref, &inner, depth + 1);
		const char *type = static_cast<const char*>(node.data);
		if (node.type4 == AnimGraphNode::NodeTypeEnum_Comment || !type)
			return {};
		auto is = [type](const char *name) {
			const char *last = std::strrchr(type, '\\');
			return !std::strcmp(last ? last + 1 : type, name);
		};

		if (is("Fragment.dtp") || is("DynamicFragment.dtp")) {
			const auto *fragment = static_cast<const dtp::FragmentNode*>(node.namedNodeData);
			if (!fragment || fragment->extIndex == ~0u) // the game chooses those of the second kind
				return {};
			const uint8_t *entry = setting(ref, fragment->extIndex, 4);
			if (!entry)
				return {};
			uint16_t pair[2]; // kind of the list, and the number in it
			std::memcpy(pair, entry, 4);
			if (pair[0] > 1) {
				reportSkipped<"a random set of animations">();
				return {};
			}
			return {pair[1], pair[0], fragment->m_playspeed};
		}
		if (is("AutoHosted.dtp")) {
			uint32_t offset;
			if (!node.namedNodeData)
				return {};
			std::memcpy(&offset, node.namedNodeData, 4);
			const uint8_t *number = setting(ref, offset, 1);
			if (!number || *number >= data.numHostedAnimGraphs)
				return {};
			const auto& hosted = data.pHostedAnimGraphs[*number];
			return states(hosted.graph, hosted, &inner, depth + 1);
		}
		if (is("SmartMovement.dtp")) {
			// It mixes the poses for walking, which the game chooses (0x76A8E0, 0x73FB00)
			if (standing.animation < 0)
				reportSkipped<"a character whose pose for standing is not known">();
			return standing;
		}
		if (is("Hosted.dtp") && node.namedNodeData) { // it asks the game which graph to run
			uint32_t slot;
			std::memcpy(&slot, node.namedNodeData, 4);
			const dtp::NpcMovement *npc = AnimGraph_Movement(data);
			for (uint32_t i = 0; slot != 1 && npc && i < npc->numSlots; ++i)
				if (npc->slots[i].slot == slot) {
					if (npc->slots[i].graph >= data.numHostedAnimGraphs)
						return {};
					const auto& hosted = data.pHostedAnimGraphs[npc->slots[i].graph];
					return states(hosted.graph, hosted, &inner, depth + 1);
				}
			reportSkipped<"a hosted animation graph that the game chooses">();
			return wired(graph, index, 0, ref, inputs, depth + 1);
		}
		// Others change or mix poses, which is not done yet. The first input is the one they start from.
		reportSkipped<"the effect of a kind of animation node">();
		return wired(graph, index, 0, ref, inputs, depth + 1);
	}
};

}

const dtp::NpcMovement *AnimGraph_Movement(const dtp::ObjectBaseData& data) {
#ifdef ICARUS_NATIVE_RESOURCES
	return data.movement;
#else
	return static_cast<const dtp::NpcMovement*>(data.TuneDataPtr);
#endif
}

const BoneSet *AnimGraph_BoneSet(const Object& object, uint16_t number) {
	return object.boneSets && number < BoneSets::count ? object.boneSets[number] : nullptr;
}

const dtp::AnimLibrary *AnimGraph_Library(const dtp::ObjectBaseData& data) {
#ifdef ICARUS_NATIVE_RESOURCES
	return data.animationLibrary;
#else
	return reinterpret_cast<const dtp::AnimLibrary*>(data.animationsC4);
#endif
}

const dtp::AnimRandomSet *AnimGraph_RandomSet(const dtp::ObjectBaseData& data, uint32_t number) {
	if (number >= data.dwordD4)
		return nullptr;
#ifdef ICARUS_NATIVE_RESOURCES
	return data.randomSets ? data.randomSets + number : nullptr;
#else
	return data.dwordD8 ? reinterpret_cast<const dtp::AnimRandomSet*>(data.dwordD8) + number : nullptr;
#endif
}

#ifndef ICARUS_NATIVE_RESOURCES
static const char *tuneData(const dtp::ObjectBaseData& data, uint16_t family) {
	auto *tune = static_cast<const uint16_t*>(data.TuneDataPtr);
	return tune && tune[1] == family && tune[2] == 0xB00B ? reinterpret_cast<const char*>(tune) : nullptr;
}
#endif

const dtp::AnimDelays *AnimGraph_Delays(const dtp::ObjectBaseData& data) {
#ifdef ICARUS_NATIVE_RESOURCES
	return data.animDelays;
#else
	const char *tune = tuneData(data, 0x5A);
	return tune ? reinterpret_cast<const dtp::AnimDelays*>(tune + 8) : nullptr;
#endif
}

const dtp::AnimIdle *AnimGraph_Idle(const dtp::ObjectBaseData& data) {
#ifdef ICARUS_NATIVE_RESOURCES
	return data.animIdle;
#else
	const char *tune = tuneData(data, 0x55);
	return tune ? reinterpret_cast<const dtp::AnimIdle*>(tune + 0x68) : nullptr;
#endif
}

// 0x73F3D0. Every enabled set gets a score, and the first of the highest wins. A criterion that
// fits anything doubles it, one that names the value makes it four times as high.
static const dtp::MovementSet *chooseSet(const dtp::NpcMovement& movement, uint32_t mode, uint32_t aiState) {
	// What the criteria are compared with: the mode of movement (0x77E420, zero until the movement
	// system first runs), the weapon in use (0x73F310, none here) and the AI state (0x7857B0)
	const uint32_t values[3] {mode, 0, aiState};
	const dtp::MovementSet *best = nullptr;
	uint32_t bestScore = 0, bestFirst = 0;
	for (uint32_t i = 0; i < movement.numSets; ++i) {
		const auto& set = movement.sets[i];
		if (!set.enabled)
			continue;
		uint32_t score = 1, first = 1;
		for (uint32_t c = 0; c < 3; ++c) {
			const auto& criterion = set.criteria[c];
			if (criterion.any)
				score <<= 1;
			else
				for (uint32_t k = 0; k < criterion.count; ++k)
					if (criterion.values[k] == values[c]) {
						score <<= 2;
						break;
					}
			if (!c)
				first = score;
		}
		if (!best || score > bestScore || (score == bestScore && first > bestFirst))
			best = &set, bestScore = score, bestFirst = first;
	}
	return best;
}

AnimGraphChoice MovementStanding(const dtp::NpcMovement& movement, uint32_t aiState) {
	const dtp::MovementSet *best = chooseSet(movement, 0, aiState);
	if (!best)
		return {};
	// The planner plays the idle animation while it stands (0x740B50, 0x7441C5). The start is the pose
	// that it shows on the way there (0x73FB00). Idle animations mostly hold movement only, which
	// belongs on top of that pose.
	AnimGraphChoice choice;
	if (best->start.animation && *best->start.animation != 0xFFFF)
		choice = {*best->start.animation, best->start.list == 1};
	if (best->idle.animation && *best->idle.animation != 0xFFFF) {
		const AnimGraphChoice start = choice;
		choice = {*best->idle.animation, best->idle.list == 1};
		choice.pose = start.animation, choice.poseList = start.list;
	}
	return choice;
}

// 0x740250, 0x73EBF0. The modes 0 to 2 have the same set in all people that were looked at, 3 runs.
AnimGraphChoice MovementWalking(const dtp::NpcMovement& movement, uint32_t aiState, float random, bool runs) {
	const dtp::MovementSet *set = chooseSet(movement, runs ? 3 : 0, aiState);
	const dtp::MovementAnim *anim = nullptr;
	if (set && set->loops && set->numLoops && set->loopKind == dtp::MovementSet::Weighted) {
		auto *loops = static_cast<const dtp::MovementLoop*>(set->loops);
		anim = &loops[0].anim;
		float left = 0.f;
		for (uint32_t i = 0; i < set->numLoops; ++i)
			left += loops[i].weight;
		left *= random;
		for (uint32_t i = 0; i < set->numLoops; ++i)
			if ((left -= loops[i].weight) <= 0.f) {
				anim = &loops[i].anim;
				break;
			}
	} else if (set && set->loops && set->loopKind == dtp::MovementSet::Directions) {
		anim = static_cast<const dtp::MovementAnim*>(set->loops);
	}
	if (!anim || !anim->animation || *anim->animation == 0xFFFF)
		return {};
	return {*anim->animation, anim->list == 1};
}

AnimGraphChoice AnimGraph_Choose(const dtp::ObjectBaseData& data, AnimConditionCheck check, AnimGraphChoice standing) {
	if (!data.hasAnimGraph || !data.pAnimGraph)
		return {};
	Walk walk {data, check, standing};
	return walk.states(data.pAnimGraph->graph, *data.pAnimGraph, nullptr, 0);
}

}
