#pragma once
#include <memory>
#include "AnimGraphFragmentNode.h"

namespace cdc {

// How a character stands or walks, and the change between them. In place of the SmartMovement node of
// retail (0x76B0B0), which mixes seven animations. The walk goes on the spot here: its root bone stays,
// and the game moves the instance.
class AnimMovementNode : public AnimPipelineNode {
	static constexpr float fadeTime = 0.25f * 3000.f; // in the time of animations. An assumption
	AnimGraphRun& run;
	std::unique_ptr<AnimGraphFragmentNode> walk; // null until it is needed
	AnimAnswer answer;
	float weight = 0.f; // of walking
	uint32_t updated = ~0u;
	AnimPose standPose, walkPose;
public:
	AnimMovementNode(AnimGraphRun& run, IAnimGraphNode *standing);
	void Activate(Instance*, float) override;
	float GetNextSyncPoint(AnimSyncInfoData*) override;
	void Update(AnimUpdateData*) override;
	void PrePhysics(AnimContextData*) override;
	float Weight() const { return weight; }
};

}
