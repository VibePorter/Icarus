#include <algorithm>
#include "AnimInterpNode.h"
#include "AnimData.h"
#include "AnimGraphRun.h"
#include "cdcMath/VectorInlines.h"

namespace cdc {

void AnimHeldPoseNode::PrePhysics(AnimContextData *data) {
	if (pose.buffer)
		data->pose->Mix(pose, 1.f, pose, 0.f);
}

AnimInterpNode::AnimInterpNode(AnimGraphRun& run) :
	AnimPipelineNode(&run.component, 2, false), run(run)
{
}

void AnimInterpNode::Start(IAnimGraphNode *from, IAnimGraphNode *to, float duration) {
	SetInput(0, from);
	SetInput(1, to);
	this->duration = duration;
	progress = duration > 0.f ? 0.f : 1.f;
}

float AnimInterpNode::GetNextSyncPoint(AnimSyncInfoData *sync) { // 0x4615D0
	const float next = AnimPipelineNode::GetNextSyncPoint(sync);
	return IsDone() ? next : std::min(next, (1.f - progress) * duration);
}

void AnimInterpNode::GetSyncInfo(AnimSyncInfoData *sync, float *elapsedOut, float *durationOut) { // 0x4616A0
	if (GetInput(1))
		GetInput(1)->GetSyncInfo(sync, elapsedOut, durationOut);
}

void AnimInterpNode::Update(AnimUpdateData *data) { // 0x4616B0
	if (!IsDone()) {
		progress += data->dt / duration;
		if (progress > 0.99999f)
			progress = 1.f;
	}
	AnimPipelineNode::Update(data);
}

void AnimInterpNode::PrePhysics(AnimContextData *data) { // 0x4618E0
	if (IsDone()) {
		if (GetInput(1))
			GetInput(1)->PrePhysics(data);
		return;
	}
	if (!GetInput(0) || !GetInput(1))
		return;
	// TODO: transitions can name a curve, which is in the global data (0x461820)
	run.Capture(*GetInput(0), from);
	run.Capture(*GetInput(1), to);
	data->pose->Mix(from, 1.f - progress, to, progress);
}

}
