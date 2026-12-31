#include <algorithm>
#include "AnimOccupationNode.h"
#include "cdcAnim/AnimData.h"

namespace cdc {

AnimOccupationNode::AnimOccupationNode(AnimGraphRun& run, IAnimGraphNode *standing, const Occupation& occupation, bool other) :
	AnimPipelineNode(&run.component, 1, false), run(run), occupation(occupation), other(other)
{
	SetInput(0, standing);
}

// The way on by weight, null without. 0x64F280
const Occupation::Exit *AnimOccupationNode::Exit(uint32_t index) const {
	const Occupation::State& from = occupation.states[index];
	const Occupation::Exit *found[10];
	uint32_t count = 0;
	int64_t sum = 0;
	for (uint32_t i = 0; i < from.numExits && count < 10; i++) {
		const Occupation::Exit& exit = occupation.exits[from.firstExit + i];
		if (exit.target == occupation.end || exit.weight <= 0)
			continue;
		found[count++] = &exit;
		sum += exit.weight;
	}
	int64_t left = std::min(int64_t(double(AnimGraphRun::Random()) * double(sum)), sum - 1);
	for (uint32_t i = 0; i < count; i++)
		if ((left -= found[i]->weight) < 0)
			return found[i];
	return nullptr;
}

void AnimOccupationNode::Enter(uint32_t index, float blend) { // 0x650420
	// States without an animation pass on at once. In a circle there is none to find
	for (size_t i = 0; i <= occupation.states.size(); i++) {
		const Occupation::State& next = occupation.states[index];
		const bool skipped = index == occupation.start && run.host.AtPlace() == AnimGraphHost::Place::There; // 0x650057
		if (next.kind == Occupation::Animation && !skipped) {
			const uint16_t animation = other && next.otherAnimation != 0xFFFF ? next.otherAnimation : next.animation;
			if (animation == 0xFFFF)
				break;
			auto node = std::make_unique<AnimGraphFragmentNode>(run, AnimAnswer {animation, 0, 0, occupation.object}, 1.f);
			node->Activate(nullptr, 0.f);
			previous = Shows() && blend > 0.f ? std::move(current) : nullptr;
			current = std::move(node);
			state = index;
			progress = 0.f;
			duration = blend * 100.f;
			wait = retryTime;
			if (!Shows())
				AnimGraphRun::Report("the animations of an occupation are not loaded");
			return;
		}
		const Occupation::Exit *exit = skipped || next.kind == Occupation::Through || next.kind == Occupation::Together ? Exit(index) : nullptr;
		if (!exit)
			break;
		index = exit->target;
		blend = exit->blend;
	}
	Stop();
	over = true;
}

void AnimOccupationNode::Activate(Instance *instance, float time) {
	AnimPipelineNode::Activate(instance, time);
	over = false;
	Stop();
	wait = 0.f;
	if (run.host.AtPlace() != AnimGraphHost::Place::Away)
		Enter(occupation.start, 0.f);
}

float AnimOccupationNode::GetNextSyncPoint(AnimSyncInfoData *sync) {
	const float next = AnimPipelineNode::GetNextSyncPoint(sync);
	return Shows() ? std::min(next, current->GetNextSyncPoint(sync)) : next;
}

void AnimOccupationNode::Update(AnimUpdateData *data) {
	if (updated == run.step)
		return;
	updated = run.step;
	AnimPipelineNode::Update(data);
	if (run.host.AtPlace() == AnimGraphHost::Place::Away) { // it starts again once they are
		Stop();
		over = false;
		wait = 0.f;
		return;
	}
	if (over)
		return;
	if (!Shows()) { // the animations are not there yet, or not any more
		if ((wait -= data->dt) <= 0.f)
			Enter(occupation.start, 0.f);
		return;
	}
	current->Update(data);
	if (previous) {
		previous->Update(data);
		if ((progress += data->dt) >= duration)
			previous = nullptr;
	}
	if (!current->HasEnded())
		return;
	if (const Occupation::Exit *exit = Exit(state)) // 0x650550
		Enter(exit->target, exit->blend);
	else
		Stop(), over = true;
}

void AnimOccupationNode::PrePhysics(AnimContextData *data) {
	if (!Shows())
		return AnimPipelineNode::PrePhysics(data);
	if (!previous || !previous->HasPose())
		return current->PrePhysics(data);
	run.Capture(*previous, from);
	run.Capture(*current, to);
	const float part = progress / duration;
	data->pose->Mix(from, 1.f - part, to, part);
}

}
