#pragma once
#include <memory>
#include <vector>
#include "cdc/dtp/animationstategraph.h"
#include "cdcAnim/AnimGraphRun.h"
#include "cdcAnim/IAnimGraphNode.h"

namespace cdc {

// How a transition gets from one pose to another, 0x4648A1
struct AnimBlend {
	float duration = 0.f, start = 0.f; // frames of 1/30 s. The new state starts at the second minus the first
	bool freezeOld = true; // else the old state goes on during the blend
	bool freezeNew = false; // the new state waits in its first pose for the end of the blend
};

// A state graph that is running, retail has it at 0xA8DCAC. One of its states is the current one.
// Transient states only lead to other ones, and exit states send a trigger to the whole graph.
class AnimStateGraph : public IAnimGraphNode {
	struct Blending;

	AnimGraphRun& run;
	const dtp::AnimStateGraph& graph;
	const dtp::AnimGraphRootRef& ref;
	AnimGraphScope *const outer;
	const uint32_t outerNode, depth;
	std::vector<IAnimGraphNode*> states; // null until they are entered
	std::unique_ptr<Blending> blending; // once needed
	std::vector<const dtp::AnimStateGraph::Edge*> taken; // by Take
	int32_t current = -1; // none while the graph is not active
	float time = 0.f; // in this state, 1/3000 s
	IAnimGraphNode *active = nullptr; // that gives the pose
	IAnimGraphNode *oldNode = nullptr, *newNode = nullptr; // to deactivate. The old one only while it goes on
	uint32_t users = 0; // that activated this one
	uint32_t updated = 0;
	IAnimGraphNode *output = nullptr;

	bool Is(uint32_t state, dtp::AnimStateGraph::AnimPipeOrStateGraph type) const;
	int16_t StateTrigger(uint32_t state) const; // of transient and exit states
	IAnimGraphNode *Node(uint32_t state);
	const dtp::AnimStateGraph::Edge *Find(uint32_t from, int16_t trigger);
	bool Matches(const dtp::AnimStateGraph::Edge& edge, int16_t trigger);
	int Holds(const dtp::AnimStateGraph::Edge& edge, const dtp::TransitionCondition& condition);
	bool Take(int16_t trigger, const AnimBlend *blend);
	void Enter(uint32_t state, const AnimBlend& blend);
	void Hold(); // keeps the pose of now instead of the nodes that gave it
	void Release();
	void EndBlend();
public:
	AnimStateGraph(AnimGraphRun& run, const dtp::AnimStateGraph& graph, const dtp::AnimGraphRootRef& ref,
		AnimGraphScope *outer, uint32_t outerNode, uint32_t depth);
	~AnimStateGraph() override;

	int32_t GetState() const { return current; }
	bool IsBlending() const;

	void Activate(Instance*, float) override;
	void Deactivate(Instance*) override;
	float GetNextSyncPoint(AnimSyncInfoData*) override; // takes transitions without a trigger
	void GetSyncInfo(AnimSyncInfoData*, float *elapsedOut, float *durationOut) override;
	void Update(AnimUpdateData*) override;
	void PrePhysics(AnimContextData*) override;
	bool TriggerTransition(Instance*, int16_t trigger) override;
	bool HasPose() override;

	IAnimGraphNode *GetOutput(uint32_t) override { return output; }
	uint32_t GetNumOutputs() override { return 1; }
	void SetOutput(uint32_t, IAnimGraphNode *node) override { output = node; }
	IAnimGraphNode *GetInput(uint32_t) override { return nullptr; } // see AnimGraphScope
	uint32_t GetNumInputs() override { return 0; }
	void SetInput(uint32_t, IAnimGraphNode*) override {}
};

}
