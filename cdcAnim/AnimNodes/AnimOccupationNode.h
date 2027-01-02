#pragma once
#include <memory>
#include "AnimGraphFragmentNode.h"
#include "cdcResource/OccupationData.h"

namespace cdc {

// The animations of an occupation one after the other, over the usual way to stand. That is shown while
// they are not loaded, and if there is no way on. Retail has a player beside the graph (0x650120), which
// gives its dynamic fragments the animations. A change of the occupation is a blend, which is not from retail.
class AnimOccupationNode : public AnimPipelineNode {
	static constexpr float retryTime = 3000.f; // in the time of animations: 1 s
	AnimGraphRun& run;
	static constexpr float changeTime = 1200.f; // 0.4 s
	std::shared_ptr<const Occupation> occupation; // of the host, null without
	bool other = false; // which of the two animations of a state
	// The previous one until the blend is over. Without one that is from or to the usual way to stand
	std::unique_ptr<AnimGraphFragmentNode> current, previous;
	uint32_t state = 0;
	bool over = false; // it led nowhere
	bool arrives = false; // its first animation begins with a blend
	float wait = 0.f, progress = 0.f, duration = 0.f;
	uint32_t updated = ~0u;
	AnimPose from, to;

	void Enter(uint32_t state, float blend);
	const Occupation::Exit *Exit(uint32_t state) const;
	void Change();
	void Stop() { current.reset(); previous.reset(); progress = duration = 0.f; }
	bool Blends() const { return progress < duration; }
	bool Shows() { return current && current->HasPose(); }
public:
	AnimOccupationNode(AnimGraphRun& run, IAnimGraphNode *standing);
	void Activate(Instance*, float) override;
	float GetNextSyncPoint(AnimSyncInfoData*) override;
	void Update(AnimUpdateData*) override;
	void PrePhysics(AnimContextData*) override;
	bool HasPose() override { return Shows() || AnimPipelineNode::HasPose(); }
	int32_t State() { return Shows() ? int32_t(state) : -1; }
};

}
