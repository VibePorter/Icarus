#pragma once
#include <memory>
#include "AnimGraphFragmentNode.h"
#include "cdcResource/OccupationData.h"

namespace cdc {

// The animations of an occupation one after the other, over the usual way to stand. That is shown while
// they are not loaded, and if there is no way on. Retail has a player beside the graph (0x650120), which
// gives its dynamic fragments the animations.
class AnimOccupationNode : public AnimPipelineNode {
	static constexpr float retryTime = 3000.f; // in the time of animations: 1 s
	AnimGraphRun& run;
	const Occupation& occupation; // of the host
	const bool other; // which of the two animations of a state
	std::unique_ptr<AnimGraphFragmentNode> current, previous; // the previous one until the blend is over
	uint32_t state = 0;
	bool over = false; // it led nowhere
	float wait = 0.f, progress = 0.f, duration = 0.f;
	uint32_t updated = ~0u;
	AnimPose from, to;

	void Enter(uint32_t state, float blend);
	const Occupation::Exit *Exit(uint32_t state) const;
	void Stop() { current.reset(); previous.reset(); }
	bool Shows() { return current && current->HasPose(); }
public:
	AnimOccupationNode(AnimGraphRun& run, IAnimGraphNode *standing, const Occupation& occupation, bool other);
	void Activate(Instance*, float) override;
	float GetNextSyncPoint(AnimSyncInfoData*) override;
	void Update(AnimUpdateData*) override;
	void PrePhysics(AnimContextData*) override;
	bool HasPose() override { return Shows() || AnimPipelineNode::HasPose(); }
	int32_t State() { return Shows() ? int32_t(state) : -1; }
};

}
