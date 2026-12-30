#include <algorithm>
#include "AnimFaceFxNode.h"
#include "cdcAnim/AnimData.h"
#include "cdcAnim/AnimGraphRun.h"
#include "cdcAnim/AnimPose.h"
#include "cdcMath/VectorInlines.h"
#include "cdcWorld/cdcWorldTypes.h"
#include "game/Animation/AnimNodes/AnimAdditiveLookAtNode.h"

namespace cdc {

void FaceActor_Blend(const FaceActor& actor, const std::vector<FaceBonePose>& face, float weight, const BoneSet *bones,
	AnimSegment *segments, uint32_t numSegments)
{
	for (size_t i = 0; i < face.size() && i < actor.bones.size(); i++) {
		const uint64_t segment = uint64_t(actor.firstSegment) + i;
		if (segment >= numSegments)
			break;
		if (BoneSet_GetWeight(bones, int32_t(segment)) < 1e-5f)
			continue;
		const float share = std::clamp(weight * actor.bones[i].weight, 0.f, 1.f);
		AnimSegment& to = segments[segment];
		static_cast<Vector&>(to.rot) = to.rot * (1.f - share) + face[i].rotation * share;
		static_cast<Vector&>(to.trans) = to.trans * (1.f - share) + face[i].position * share;
	}
}

AnimFaceFxNode::AnimFaceFxNode(AnimGraphRun& run, IAnimGraphNode *pose, const Settings& settings) :
	AnimPipelineNode(&run.component, 1, false), run(run), settings(settings)
{
	SetInput(0, pose);
}

void AnimFaceFxNode::GetSyncInfo(AnimSyncInfoData *sync, float *elapsedOut, float *durationOut) {
	if (GetInput(0))
		GetInput(0)->GetSyncInfo(sync, elapsedOut, durationOut);
	else
		AnimPipelineNode::GetSyncInfo(sync, elapsedOut, durationOut);
}

void AnimFaceFxNode::Update(AnimUpdateData *data) {
	AnimPipelineNode::Update(data);
	if (updated == run.step)
		return;
	updated = run.step;
	const FacePlayer *face = run.component.GetFace();
	const float step = settings.fade > 0.f ? data->dt / 100.f / settings.fade : 1.f;
	fade = std::clamp(fade + (face && face->IsPlaying() ? step : -step), 0.f, 1.f);
}

void AnimFaceFxNode::PrePhysics(AnimContextData *data) {
	if (!GetInput(0) || !data->pose || !data->pose->buffer)
		return;
	GetInput(0)->PrePhysics(data);
	const FacePlayer *face = run.component.GetFace();
	if (!face || !(fade > 0.f))
		return;
	if (face->IsPlaying()) {
		face->GetValues(values);
		FaceActor_GetPose(face->actor, values, last);
	}
	if (last.empty())
		return;
	const float weight = settings.weightVariable == ~0u ? settings.weight : run.GetNumber(settings.weightVariable);
	// Before something is blended with a bone that no animation mentions
	data->pose->KeepBindOffsets(data->model->GetSegmentList(), data->model->oldNumSegments);
	// Blends of the graph give each input a pose of its own, so the pose is complete here
	FaceActor_Blend(face->actor, last, std::clamp(weight * fade, 0.f, 1.f), settings.bones,
		data->pose->buffer->segments, data->pose->buffer->numSegments);
}

}
