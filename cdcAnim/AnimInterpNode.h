#pragma once
#include "AnimPipelineNode.h"
#include "AnimPose.h"

namespace cdc {

class AnimGraphRun;

// A pose that does not move, for example of a state that was left
class AnimHeldPoseNode : public AnimPipelineNode {
public:
	AnimPose pose;
	bool ofAnimation = true; // see HasPose
	explicit AnimHeldPoseNode(AnimComponentV2 *ac) : AnimPipelineNode(ac, 0, false) {}
	void PrePhysics(AnimContextData*) override;
	bool HasPose() override { return ofAnimation; }
};

// Goes from the pose of input 0 to that of input 1. Retail has it at 0xA8DA74.
class AnimInterpNode : public AnimPipelineNode {
	AnimGraphRun& run;
	AnimPose from, to;
	float progress = 1.f; // 24, 0 to 1
	float duration = 0.f; // 28
public:
	explicit AnimInterpNode(AnimGraphRun& run);
	void Start(IAnimGraphNode *from, IAnimGraphNode *to, float duration);
	bool IsDone() const { return progress >= 1.f; }
	float GetNextSyncPoint(AnimSyncInfoData*) override;
	void GetSyncInfo(AnimSyncInfoData*, float *elapsedOut, float *durationOut) override;
	void Update(AnimUpdateData*) override;
	void PrePhysics(AnimContextData*) override;
};

}
