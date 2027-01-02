#include <algorithm>
#include "AnimCrouchNode.h"
#include "cdcAnim/AnimData.h"

namespace cdc {

AnimCrouchNode::AnimCrouchNode(AnimGraphRun& run, IAnimGraphNode *upright) :
	AnimPipelineNode(&run.component, 1, false), run(run)
{
	SetInput(0, upright);
}

AnimGraphFragmentNode *AnimCrouchNode::Current() {
	if (down && down->HasPose() && !down->HasEnded())
		return down.get();
	return hide && hide->HasPose() ? hide.get() : nullptr;
}

void AnimCrouchNode::Activate(Instance *instance, float time) {
	run.crouched = weight = 0.f;
	crouches = false;
	AnimPipelineNode::Activate(instance, time);
}

float AnimCrouchNode::GetNextSyncPoint(AnimSyncInfoData *sync) {
	const float next = AnimPipelineNode::GetNextSyncPoint(sync);
	AnimGraphFragmentNode *low = weight > 0.f ? Current() : nullptr;
	return low ? std::min(next, low->GetNextSyncPoint(sync)) : next;
}

void AnimCrouchNode::Update(AnimUpdateData *data) {
	if (updated == run.step)
		return;
	updated = run.step;
	AnimPipelineNode::Update(data);
	const uint32_t wanted = run.host.Crouching();
	if (wanted && !crouches) {
		if (!hide || wanted != object) {
			object = wanted;
			down = std::make_unique<AnimGraphFragmentNode>(run, AnimAnswer {downAnimation, 1, 0, object}, 1.f);
			hide = std::make_unique<AnimGraphFragmentNode>(run, AnimAnswer {hideAnimation, 1, 1, object}, 1.f);
		}
		down->Activate(data->instance, 0.f);
		hide->Activate(data->instance, 0.f);
	}
	crouches = wanted != 0;
	AnimGraphFragmentNode *low = Current();
	if (!low) { // not loaded, or not any more
		run.crouched = weight = 0.f;
		return;
	}
	weight = std::clamp(weight + (crouches ? data->dt / downTime : -data->dt / upTime), 0.f, 1.f);
	run.crouched = weight;
	if (weight > 0.f)
		low->Update(data);
}

void AnimCrouchNode::PrePhysics(AnimContextData *data) {
	if (!GetInput(0))
		return;
	AnimGraphFragmentNode *low = weight > 0.f ? Current() : nullptr;
	if (!low)
		return GetInput(0)->PrePhysics(data);
	run.Capture(*low, lowPose);
	if (weight >= 1.f) {
		data->pose->Mix(lowPose, 1.f, lowPose, 0.f);
		return;
	}
	run.Capture(*GetInput(0), uprightPose);
	data->pose->Mix(uprightPose, 1.f - weight, lowPose, weight);
}

}
