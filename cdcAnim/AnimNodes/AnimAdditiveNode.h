#pragma once
#include "cdcAnim/AnimPipelineNode.h"

namespace cdc {

// Adds an animation that only holds movement (AnimFragment::mHasSubtractedFrame) to a pose. Input 0
// gives the pose, input 1 the movement. A bone that the pose does not mention is where the model has
// it. Rotations are added as they are stored, which is exact for small ones only. How retail combines
// them was not read.
class AnimAdditiveNode : public AnimPipelineNode {
public:
	explicit AnimAdditiveNode(AnimComponentV2 *ac, bool addToChain = true) : AnimPipelineNode(ac, 2, addToChain) {}
	void PrePhysics(AnimContextData*) override;
};

}
