#pragma once
#include <memory>
#include "AnimGraphFragmentNode.h"

namespace cdc {

// How a person hides behind low cover, over how they stand and walk. The animations are in the library of
// their weapon, with the same numbers in those of all weapons. Retail gets there through the graph of the
// weapon (InstanceHosted, 0x768710), with layers and a mirrored pose that are missing here.
class AnimCrouchNode : public AnimPipelineNode {
	static constexpr float downTime = 0.15f * 3000.f, upTime = 0.4f * 3000.f; // in the time of animations. Assumptions
	AnimGraphRun& run;
	std::unique_ptr<AnimGraphFragmentNode> down, hide; // null until they are needed
	uint32_t object = 0; // of the weapon that they are from
	bool crouches = false;
	float weight = 0.f; // of crouching
	uint32_t updated = ~0u;
	AnimPose uprightPose, lowPose;

	AnimGraphFragmentNode *Current(); // null without an animation
public:
	static constexpr int32_t downAnimation = 37, hideAnimation = 38;

	AnimCrouchNode(AnimGraphRun& run, IAnimGraphNode *upright);
	void Activate(Instance*, float) override;
	float GetNextSyncPoint(AnimSyncInfoData*) override;
	void Update(AnimUpdateData*) override;
	void PrePhysics(AnimContextData*) override;
};

}
