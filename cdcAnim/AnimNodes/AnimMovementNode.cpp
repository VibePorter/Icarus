#include <algorithm>
#include "AnimMovementNode.h"
#include "cdcAnim/AnimData.h"
#include "cdcMath/VectorInlines.h"
#include "cdcWorld/cdcWorldTypes.h"

namespace cdc {

AnimMovementNode::AnimMovementNode(AnimGraphRun& run, IAnimGraphNode *standing) :
	AnimPipelineNode(&run.component, 1, false), run(run)
{
	SetInput(0, standing);
}

void AnimMovementNode::Activate(Instance *instance, float time) {
	weight = 0.f;
	AnimPipelineNode::Activate(instance, time);
}

float AnimMovementNode::GetNextSyncPoint(AnimSyncInfoData *sync) {
	const float next = AnimPipelineNode::GetNextSyncPoint(sync);
	return walk && weight > 0.f ? std::min(next, walk->GetNextSyncPoint(sync)) : next;
}

void AnimMovementNode::Update(AnimUpdateData *data) {
	run.movementStep = run.step;
	if (updated == run.step)
		return;
	updated = run.step;
	AnimPipelineNode::Update(data);
	AnimAnswer wanted;
	const bool walks = run.host.Walking(wanted);
	if (walks && weight <= 0.f) {
		if (!walk || wanted.animation != answer.animation || wanted.list != answer.list) {
			answer = wanted;
			walk = std::make_unique<AnimGraphFragmentNode>(run, answer, 1.f);
		}
		walk->Activate(data->instance, 0.f);
	}
	const float step = data->dt / fadeTime;
	weight = std::clamp(weight + (walks ? step : -step), 0.f, 1.f);
	if (walk && weight > 0.f)
		walk->Update(data);
}

void AnimMovementNode::PrePhysics(AnimContextData *data) {
	if (!GetInput(0))
		return;
	if (!walk || weight <= 0.f || !walk->HasPose())
		return GetInput(0)->PrePhysics(data);
	run.Capture(*walk, walkPose);
	if (walkPose.buffer->numSegments) {
		const Segment& root = data->model->GetSegmentList()[0];
		walkPose.buffer->segments[0].trans.x = root.pivot.x;
		walkPose.buffer->segments[0].trans.y = root.pivot.y;
	}
	if (weight >= 1.f) {
		data->pose->Mix(walkPose, 1.f, walkPose, 0.f);
		return;
	}
	run.Capture(*GetInput(0), standPose);
	data->pose->Mix(standPose, 1.f - weight, walkPose, weight);
}

}
