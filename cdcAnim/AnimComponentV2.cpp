#include "AnimComponentV2.h"
#include "cdcAnim/AnimData.h"
#include "cdcAnim/AnimFragment.h"
#include "cdcAnim/AnimGraph.h"
#include "cdc/dtp/animation.h"
#include "cdc/dtp/npcmovement.h"
#include "cdcAnim/AnimNodes/AnimAdditiveNode.h"
#include "cdcAnim/AnimNodes/AnimFragmentNode.h"
#include "cdcAnim/AnimPoseNode.h"
#include "cdcAnim/IAnimGraphNode.h" // for cdc::AnimContextData
#include "cdcKit/Animation/anitracker.h"
#include "cdcMath/MathUtil.h"
#include "cdcMath/VectorInlines.h"
#include "cdcWorld/cdcWorldTypes.h" // for dtp::Model*
#include "cdcWorld/Instance.h"
#include "cdcWorld/Object.h"
#include "game/script/game/AnimConditions.h"

namespace cdc {

BoneSet AnimComponentV2::s_allBones {1.0, 0, 249};

AnimComponentV2::AnimComponentV2(Instance *instance) :
	instance(instance)
{
	// TODO
}

AnimComponentV2::~AnimComponentV2() {
	while (firstNode) {
		auto *node = firstNode;
		firstNode = node->nextNode;
		delete node;
	}
}

void AnimComponentV2::Init(dtp::Model *model) {
	// TODO
	this->model = model;

	if (true) { // HACK
		Object *object = instance->object;
		AnimFragment *fragment = nullptr;
		// Characters play what their graph starts with. The other objects repeat their first
		// animation, as nothing sends their graphs the triggers that move them.
		const dtp::AnimEntry *entry = object->numAnims > 0 ? object->animations : nullptr;
		const dtp::AnimEntry *pose = nullptr; // that `entry` moves, if it only holds movement
		if (instance->objectFamilyId == 0x53 && object->dtpData) {
			const dtp::NpcMovement *movement = AnimGraph_Movement(*object->dtpData);
			const AnimGraphChoice choice = AnimGraph_Choose(*object->dtpData, &AnimConditionOfActor,
				movement ? MovementStanding(*movement, actorAiState) : AnimGraphChoice {});
			const dtp::AnimLibrary *library = AnimGraph_Library(*object->dtpData);
			auto find = [&](int32_t number, uint32_t list) -> const dtp::AnimEntry* {
				const uint32_t count = list ? library ? library->count : 0 : object->numAnims;
				if (number < 0 || uint32_t(number) >= count)
					return nullptr;
				return (list ? library->animations : object->animations) + number;
			};
			if (const dtp::AnimEntry *chosen = find(choice.animation, choice.list)) {
				entry = chosen;
				mTimeScale = choice.speed;
				pose = find(choice.pose, choice.poseList);
			}
		}
		auto load = [](const dtp::AnimEntry *from) -> AnimFragment* {
			const int32_t i = from ? ANITRACKER_FindAnimation(from->animID) : -1;
			return i != -1 ? (AnimFragment*)aniTracker[i].animationData : nullptr;
		};
		fragment = load(entry);
		AnimFragment *under = load(pose);
		if (under && fragment && !fragment->mHasSubtractedFrame)
			under = nullptr; // a complete animation
		if (!fragment)
			fragment = under, under = nullptr;

		if (fragment) {
			graphOutput = new AnimFragmentNode(this, fragment);
			if (under) {
				auto *sum = new AnimAdditiveNode(this);
				sum->SetInput(0, new AnimFragmentNode(this, under));
				sum->SetInput(1, graphOutput);
				graphOutput = sum;
			}
			poseNode = CreatePoseNode();
			poseNode->SetInput(0, graphOutput);
		}
	}
}

void AnimComponentV2::Update(float fFrameTime) {
	// HACK
	if (graphOutput) {
		if (fFrameTime < 0.0f)
			fFrameTime = 1/30.f  * 30; // TODO
		AnimUpdateData data {
			.instance = instance,
			.dt = mTimeScale * (100.0f * fFrameTime),
			.ptr8 = nullptr,
			.floatC = 0.0f,
			.weight = 1.0f,
			.updateFlags = 0x10
		};
		graphOutput->Update(&data);
	}
}

AnimPoseNode *AnimComponentV2::CreatePoseNode() {
	return new AnimPoseNode(this, true);
}

void AnimComponentV2::BuildTransforms() {
	if (!poseNode)
		return;

	poseNode->pose.AllocSegs(model->oldNumSegments, instance, 1);
	poseNode->pose.ClearSegValues(1.0);
	PrePhysics();
	if (instance->objectFamilyId == 0x53)
		KeepBindOffsets();
	// TODO
	BuildSegTransforms();
}

void AnimComponentV2::PrePhysics() {
	if (graphOutput) { // TODO
		AnimContextData data;
		data.instance = instance;
		data.model = model;
		data.boneSet = &s_allBones;
		data.weight = 1.0f;
		poseNode->PrePhysics(&data);
	}
}

void AnimComponentV2::TriggerStateTransition(uint32_t trigger, uint32_t hackAnimIndex, bool hackLoop) {
	// Absent if the first animation was not loaded. Characters can have more than one animation.
	if (auto *fragment = dynamic_cast<AnimFragmentNode*>(graphOutput))
		fragment->SetAnimData(hackAnimIndex, hackLoop);
}

// A bone that the animation does not mention stays where the model has it. It would end up at its
// parent, which tears faces apart. Only for characters, objects are not checked.
void AnimComponentV2::KeepBindOffsets() {
	AnimBuffer *buffer = poseNode->pose.buffer;
	AnimSegment *segments = buffer ? buffer->segments : nullptr;
	if (!segments)
		return;
	const Segment *bind = model->GetSegmentList();
	for (uint32_t i = 1; i < model->oldNumSegments; i++)
		if (segments[i].trans.IsZero3() && segments[i].rot.IsZero3())
			segments[i].trans = {bind[i].pivot};
}

void AnimComponentV2::BuildSegTransformForRoot(Matrix& a, Matrix& b) {
	AnimBuffer *buffer = poseNode->pose.buffer;
	AnimSegment *segments = buffer ? buffer->segments : nullptr;
	if (!segments || segments[0].trans.IsZero3() && segments[0].rot.IsZero3()) {
		a = b;

	} else {
		Quat rot { segments[0].rot };
		MathUtil::QuatLogToMatrix(&a, &rot);
		a.m[3][0] = segments[0].trans.x;
		a.m[3][1] = segments[0].trans.y;
		a.m[3][2] = segments[0].trans.z;
		a = b * a;
		b = a;
	}
	//
}

void AnimComponentV2::BuildSegTransforms() {
	Segment *modelSegments = model->GetSegmentList();
	int32_t parent0 = int32_t(modelSegments[0].parent); // index -1 is valid
	// The offset of the root moves the instance, for as long as it is there. A character stands
	// where it was placed: retail moves it with its walking system only, which does not exist here,
	// so for characters the offset is part of the pose and no more.
	Matrix placed = matrices[parent0];
	BuildSegTransformForRoot(matrices[0], instance->objectFamilyId == 0x53 ? placed : matrices[parent0]);

	AnimBuffer *buffer = poseNode->pose.buffer;
	AnimSegment *animSegments = buffer ? buffer->segments : nullptr;
	uint32_t numSegments = model->oldNumSegments;
	uint32_t numSegments2 = model->GetNumSegments();
	for (int i=1; i<numSegments; i++) {
		MathUtil::QuatLogToMatrix(&matrices[i], (Quat const*)&animSegments[i].rot);
		matrices[i].m[3][0] = animSegments[i].trans.x;
		matrices[i].m[3][1] = animSegments[i].trans.y;
		matrices[i].m[3][2] = animSegments[i].trans.z;
		matrices[i] = matrices[modelSegments[i].parent] * matrices[i];
	}
	// HACK for as long as we don't have a proper cloth sim
	for (int i=numSegments; i<numSegments2; i++) {
		matrices[i] = matrices[1];
	}
}

}
