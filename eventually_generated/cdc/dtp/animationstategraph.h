#pragma once
#include <cstdint>

namespace dtp {

struct TransitionCondition; // animgraphcommon.h

struct AnimStateGraph {
	enum AnimPipeOrStateGraph : uint32_t {
		AnimPipeOrStateGraph_AnimPipe = 0x0000,
		AnimPipeOrStateGraph_StateGraph = 0x0001,
		AnimPipeOrStateGraph_TransientState = 0x0002,
		AnimPipeOrStateGraph_Exit = 0x0003,
		AnimPipeOrStateGraph_Fragment = 0x0004,
		AnimPipeOrStateGraph_Empty = 0x0005
	};

	struct State {
		uint32_t dword0;
		AnimPipeOrStateGraph type4;
		void *data;
		uint32_t dwordC;
		uint32_t dword10;
	};

	struct Edge { // dtp::AnimStateGraph::AnimStateGraphGraph::Edge
		struct ConditionalAndGroup { // line 126
			TransitionCondition *cond;
			uint32_t count4;
		};

		uint32_t fromIndex;
		uint32_t toIndex;
		uint8_t enabled_maybe8;
		uint32_t dwordC;
		uint16_t trigger_maybe10;
		// How the poses blend, see cdc::AnimBlend. Names are guessed
		uint8_t useCurve; // 12
		uint8_t keepRootPlacement; // 13
		uint8_t freezeOld; // 14
		uint8_t freezeNew; // 15
		uint8_t gap16[2];
		uint32_t curve; // 18, of the global data
		float blendDuration; // 1C, frames of 1/30 s
		float blendStart; // 20, the new state starts at this minus the duration
		uint32_t dword24;
		ConditionalAndGroup *conditionGroups28;
		uint32_t NumConditionGroups2C;
		uint32_t dword30;
		uint32_t id; // 34, some objects have settings for it
	};

	uint32_t numStates; // 0
	State *states;      // 4
	uint32_t numEdges;  // 8
	Edge *edges;        // C
	uint32_t primaryOutputIndex;
	bool doInstantiateSubgraphs;
};

static_assert(sizeof(void*) != 4 || sizeof(AnimStateGraph) == 0x18);
static_assert(sizeof(void*) != 4 || sizeof(AnimStateGraph::State) == 0x14);
static_assert(sizeof(void*) != 4 || sizeof(AnimStateGraph::Edge) == 0x38);

}
