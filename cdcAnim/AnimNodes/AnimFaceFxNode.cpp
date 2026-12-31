#include <algorithm>
#include "AnimFaceFxNode.h"
#include "cdcAnim/AnimData.h"
#include "cdcAnim/AnimGraph.h"
#include "cdcAnim/AnimGraphRun.h"
#include "cdcAnim/AnimPose.h"
#include "cdcMath/MathUtil.h"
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

const BoneSet *FaceActor_Lips(const Object& object) {
	// Retail has the numbers in a table of "globalaniminfo", as its entries 0x13 and 0x12
	for (uint16_t number : {23, 20})
		if (const BoneSet *set = AnimGraph_BoneSet(object, number))
			return set;
	return nullptr;
}

void FaceActor_Replace(const FaceActor& actor, const std::vector<FaceBonePose>& face, const BoneSet *bones,
	const Segment *segments, uint32_t numSegments, Matrix *matrices)
{
	// Not from retail, which takes all bones for a person without a set. Then the voice would hold the head, eyes and
	// lids, which the cinematic moves. These are the bones that set 20 has for nearly everybody, from the first of the face
	constexpr uint32_t usual = 1 << 2 | 0x7FF << 9 | 0xF << 23;
	std::vector<Matrix> changes(numSegments); // of the segments that moved, in the coordinates of the matrices
	std::vector<bool> moved(numSegments);
	for (uint32_t i = 1; i < numSegments; i++) {
		const uint32_t parent = segments[i].parent;
		if (parent >= i)
			continue; // no model has that
		const uint64_t bone = uint64_t(i) - actor.firstSegment;
		const bool replaced = i >= actor.firstSegment && bone < face.size() && bone < actor.bones.size() &&
			(bones ? BoneSet_GetWeight(bones, int32_t(i)) >= 1e-5f : bone < 32 && usual >> bone & 1);
		if (!replaced && !moved[parent])
			continue;
		const Matrix before = matrices[i];
		if (replaced) {
			const float weight = actor.bones[bone].weight;
			const Vector rotation = face[bone].rotation * weight, position = face[bone].position * weight;
			const Quat turn {rotation};
			Matrix local;
			MathUtil::QuatLogToMatrix(&local, &turn);
			local.m[3][0] = position.x;
			local.m[3][1] = position.y;
			local.m[3][2] = position.z;
			local.m[3][3] = 1.f;
			matrices[i] = matrices[parent] * local;
		} else
			matrices[i] = changes[parent] * before;
		Matrix from = before, inverse;
		OrthonormalInverse3x4(&inverse, from);
		changes[i] = matrices[i] * inverse;
		moved[i] = true;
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
