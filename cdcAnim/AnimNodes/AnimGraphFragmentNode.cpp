#include <algorithm>
#include <cfloat>
#include <cstring>
#include "AnimGraphFragmentNode.h"
#include "cdc/dtp/animation.h"
#include "cdc/dtp/animgamedata.h"
#include "cdc/dtp/animnodes/fragment.h"
#include "cdcAnim/AnimData.h"
#include "cdcKit/Animation/anitracker.h"
#include "cdcWorld/cdcWorldTypes.h"

namespace cdc {
namespace {

// 0x46E6C0. The weights do not have to have a sum of 1.
AnimAnswer choose(const dtp::AnimRandomSet *set) {
	float sum = 0.f;
	for (uint32_t i = 0; set && set->entries && i < set->count; i++)
		sum += std::max(set->entries[i].weight, 0.f);
	float left = AnimGraphRun::Random() * sum;
	const dtp::AnimRandomEntry *chosen = nullptr;
	for (uint32_t i = 0; set && set->entries && i < set->count; i++) {
		if (!(set->entries[i].weight > 0.f))
			continue;
		chosen = set->entries + i;
		if ((left -= chosen->weight) <= 0.f)
			break;
	}
	return chosen && chosen->animation ? AnimAnswer {*chosen->animation, chosen->list} : AnimAnswer {};
}

}

AnimGraphFragmentNode::AnimGraphFragmentNode(AnimGraphRun& run, const dtp::FragmentNode& settings, const dtp::AnimGraphRootRef& ref, bool dynamic) :
	AnimFragmentNode(&run.component, nullptr, false),
	run(run), settings(&settings), ref(&ref), dynamic(dynamic), speed(settings.m_playspeed)
{
}

AnimGraphFragmentNode::AnimGraphFragmentNode(AnimGraphRun& run, const AnimAnswer& answer, float speed) :
	AnimFragmentNode(&run.component, nullptr, false), run(run), speed(speed), answer(answer)
{
}

AnimGraphFragmentNode::~AnimGraphFragmentNode() = default;

void AnimGraphFragmentNode::Choose() {
	if (!settings)
		return;
	answer = {};
	holds = dynamic && settings->dynamicMode == 1;
	if (holds) {
		holds = run.CopyPose(held);
		return;
	}
	if (dynamic && run.host.Animation(settings->dynamicSlot, answer))
		return;
	const uint8_t *entry = settings->extIndex != ~0u ? AnimGraphRun::Setting(*ref, settings->extIndex, 4) : nullptr;
	if (!entry)
		return;
	uint16_t pair[2]; // kind of the list, and the number in it
	std::memcpy(pair, entry, 4);
	if (pair[0] <= 1)
		answer = {pair[1], pair[0]};
	else if (pair[0] == 2)
		answer = choose(AnimGraph_RandomSet(run.data, pair[1]));
	else
		AnimGraphRun::Report("a kind of list of animations is not known");
}

void AnimGraphFragmentNode::Load() {
	const dtp::AnimEntry *entry = run.Entry(answer);
	const uint32_t number = entry ? entry->animID : 0; // 0 for none
	handle = number ? ANITRACKER_FindAnimation(number) : -1;
	AnimFragment *loaded = handle != -1 ? aniTracker[handle].animationData : nullptr;
	if (loaded && (loaded->mKeyCount < 1 || (loaded->mKeyCount > 1 && loaded->mTimePerKey <= 0)))
		loaded = nullptr;
	if (loaded != fragment || number != id) {
		delete boneMap; // that of the previous animation
		boneMap = nullptr;
	}
	fragment = loaded;
	id = number;
}

bool AnimGraphFragmentNode::IsLoaded() {
	if (fragment && !(ANITRACKER_IsAnimation(handle, id) && aniTracker[handle].animationData == fragment)) {
		fragment = nullptr;
		delete boneMap;
		boneMap = nullptr;
	}
	return fragment != nullptr;
}

void AnimGraphFragmentNode::Activate(Instance*, float time) { // 0x46F350
	Choose();
	Load();
	ended = false;
	elapsedTime = time;
	if (fragment)
		elapsedTime = std::min(elapsedTime, Duration());
}

float AnimGraphFragmentNode::GetNextSyncPoint(AnimSyncInfoData*) {
	if (!IsLoaded() || IsStill() || ended || !(speed > 0.f))
		return FLT_MAX;
	return (Duration() - elapsedTime) / speed;
}

void AnimGraphFragmentNode::GetSyncInfo(AnimSyncInfoData*, float *elapsedOut, float *durationOut) {
	*elapsedOut = *durationOut = FLT_MAX;
	if (IsLoaded() && speed) {
		*elapsedOut = elapsedTime / speed;
		*durationOut = Duration() / speed;
	}
}

void AnimGraphFragmentNode::Update(AnimUpdateData *data) { // 0x46F800
	if (updated == run.step)
		return;
	updated = run.step;
	if (!IsLoaded() || IsStill() || ended)
		return;
	elapsedTime += speed * data->dt;
	if (elapsedTime - Duration() < -0.01f)
		return;
	const bool repeat = answer.loop >= 0 ? answer.loop != 0 : !settings || (settings->m_loopMode & 1);
	const int16_t *triggers = nullptr;
	uint32_t count = 0;
	if (settings && (settings->m_triggerTransitionMode != 1 || (data->updateFlags & 0x10))) {
		triggers = repeat ? settings->m_loopTriggers : settings->m_endTriggers;
		count = repeat ? settings->m_loopTriggerCount : settings->m_endTriggerCount;
	}
	for (uint32_t i = 0; triggers && i < count; i++)
		run.Trigger(triggers[i]);
	ended = !repeat;
	elapsedTime = repeat ? 0.f : Duration();
}

void AnimGraphFragmentNode::PrePhysics(AnimContextData *data) {
	if (holds)
		data->pose->Mix(held, 1.f, held, 0.f);
	else if (IsLoaded())
		AnimFragmentNode::PrePhysics(data);
	else if (!data->pose->clearedByFragment) // 0x462DF0
		data->pose->SetBind(data->model->GetSegmentList(), data->model->oldNumSegments);
	data->pose->clearedByFragment = true;
}

// Movement alone would fold a character up. Retail has more nodes that put it on a pose.
bool AnimGraphFragmentNode::HasPose() {
	return holds || (IsLoaded() && !(run.character && fragment->mHasSubtractedFrame));
}

AnimStandingNode::AnimStandingNode(AnimComponentV2 *ac, AnimGraphFragmentNode *pose, AnimGraphFragmentNode *movement) :
	AnimAdditiveNode(ac, false), pose(pose), movement(movement)
{
	SetInput(0, pose);
	SetInput(1, movement);
}

void AnimStandingNode::PrePhysics(AnimContextData *data) {
	if (movement->IsMovement() && pose->HasPose())
		AnimAdditiveNode::PrePhysics(data);
	else
		(movement->HasPose() ? movement : pose)->PrePhysics(data);
}

bool AnimStandingNode::HasPose() {
	return pose->HasPose() || movement->HasPose();
}

}
