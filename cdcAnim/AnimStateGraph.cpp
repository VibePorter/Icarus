#include <cfloat>
#include <cstring>
#include "AnimStateGraph.h"
#include "AnimComponentV2.h"
#include "AnimData.h"
#include "AnimInterpNode.h"

namespace cdc {

using dtp::TransitionCondition;
using Graph = dtp::AnimStateGraph;

struct AnimStateGraph::Blending {
	AnimInterpNode interp;
	AnimHeldPoseNode poses[2]; // of old states. A blend that is interrupted needs both
	AnimHeldPoseNode newPose;
	uint32_t used = 0; // which of the poses is the newest

	explicit Blending(AnimGraphRun& run) :
		interp(run), poses {AnimHeldPoseNode(&run.component), AnimHeldPoseNode(&run.component)}, newPose(&run.component) {}
};

AnimStateGraph::AnimStateGraph(AnimGraphRun& run, const Graph& graph, const dtp::AnimGraphRootRef& ref,
	AnimGraphScope *outer, uint32_t outerNode, uint32_t depth) :
	IAnimGraphNode(&run.component, false),
	run(run), graph(graph), ref(ref), outer(outer), outerNode(outerNode), depth(depth)
{
}

AnimStateGraph::~AnimStateGraph() = default;

bool AnimStateGraph::Is(uint32_t state, Graph::AnimPipeOrStateGraph type) const {
	return graph.states[state].type4 == type;
}

int16_t AnimStateGraph::StateTrigger(uint32_t state) const {
	int16_t trigger = 0;
	if (graph.states[state].data)
		std::memcpy(&trigger, graph.states[state].data, sizeof(trigger));
	return trigger;
}

IAnimGraphNode *AnimStateGraph::Node(uint32_t index) { // 0x460E60
	if (states.empty())
		states.resize(graph.numStates);
	if (states[index])
		return states[index];
	const Graph::State& state = graph.states[index];
	IAnimGraphNode *node = nullptr;
	switch (state.type4) {
	case Graph::AnimPipeOrStateGraph_AnimPipe:
		node = run.Pipeline(static_cast<const dtp::AnimGraphNode*>(state.data), ref, outer, outerNode, depth + 1);
		break;
	case Graph::AnimPipeOrStateGraph_StateGraph:
		node = run.StateGraph(static_cast<const Graph*>(state.data), ref, outer, outerNode, depth + 1);
		break;
	case Graph::AnimPipeOrStateGraph_Fragment:
		node = run.Fragment(static_cast<const dtp::FragmentNode*>(state.data), ref, false);
		break;
	default:
		break;
	}
	return states[index] = node ? node : run.Bind();
}

int AnimStateGraph::Holds(const Graph::Edge& edge, const TransitionCondition& condition) {
	switch (condition.type) {
	case 0:
		return AnimGraphRun::Compare(time, condition.timeComparison, condition.time * 100.f);
	case 1:
	case 2: {
		float elapsed = 0.f, duration = 0.f; // transient states play nothing
		if (edge.fromIndex == uint32_t(current)) {
			AnimSyncInfoData sync {&run.component, 0.f};
			active->GetSyncInfo(&sync, &elapsed, &duration);
		}
		return condition.type == 1 ? AnimGraphRun::Compare(elapsed, condition.timeComparison, condition.time * 100.f) :
			AnimGraphRun::Compare(elapsed / duration * 100.f, condition.timeComparison, condition.time);
	}
	case 3:
	case 4:
		return run.Variable(condition);
	default:
		return run.host.Condition(edge, condition, time / 3000.f);
	}
}

bool AnimStateGraph::Matches(const Graph::Edge& edge, int16_t trigger) { // 0x4653D0
	if (int16_t(edge.trigger_maybe10) != trigger || !edge.enabled_maybe8 || edge.toIndex >= graph.numStates)
		return false;
	for (uint32_t g = 0; g < edge.NumConditionGroups2C; g++) {
		const auto& group = edge.conditionGroups28[g];
		bool all = true;
		for (uint32_t i = 0; all && i < group.count4; i++) {
			const int result = Holds(edge, group.cond[i]);
			all = result >= 0 && (result != 0) != (group.cond[i].negate != 0);
		}
		if (all)
			return true;
	}
	return !edge.NumConditionGroups2C;
}

const Graph::Edge *AnimStateGraph::Find(uint32_t from, int16_t trigger) {
	for (uint32_t i = 0; graph.edges && i < graph.numEdges; i++)
		if (graph.edges[i].fromIndex == from && Matches(graph.edges[i], trigger))
			return graph.edges + i;
	return nullptr;
}

// 0x4645E0. Passes transient states, which can also lead on by a trigger of their own. The first
// transition says how to blend. Retail would never return from transient states that lead to each
// other, here nothing changes then.
bool AnimStateGraph::Take(int16_t trigger, const AnimBlend *blend) {
	uint32_t at = current;
	taken.clear();
	for (;;) {
		const bool transient = Is(at, Graph::AnimPipeOrStateGraph_TransientState);
		if (!taken.empty() && !transient)
			break;
		const Graph::Edge *edge = Find(at, taken.empty() ? trigger : 0);
		if (!edge && transient)
			edge = Find(at, StateTrigger(at));
		if (!edge)
			break;
		if (taken.size() > graph.numStates) {
			AnimGraphRun::Report("transient states lead to each other without an end");
			return false;
		}
		taken.push_back(edge);
		at = edge->toIndex;
	}
	if (taken.empty())
		return false;
	const Graph::Edge& first = *taken.front();
	const AnimBlend own {first.blendDuration, first.blendStart, (first.freezeOld & 1) != 0, (first.freezeNew & 1) != 0};
	for (const Graph::Edge *edge : taken)
		run.host.Taken(*edge);
	Enter(at, blend ? *blend : own);
	return true;
}

void AnimStateGraph::Release() {
	if (oldNode)
		oldNode->Deactivate(run.component.instance);
	if (newNode)
		newNode->Deactivate(run.component.instance);
	oldNode = newNode = nullptr;
}

void AnimStateGraph::Hold() {
	const uint32_t next = blending->used ^ 1; // the other one may be part of the pose
	blending->poses[next].ofAnimation = HasPose();
	run.Capture(*active, blending->poses[next].pose);
	blending->used = next;
	Release();
	active = &blending->poses[next];
}

void AnimStateGraph::Enter(uint32_t state, const AnimBlend& blend) {
	Instance *instance = run.component.instance;
	EndBlend();
	const bool exits = Is(state, Graph::AnimPipeOrStateGraph_Exit);
	// Retail has no pose for a transient state either that leads nowhere for now. Here it keeps the last one.
	const bool stays = exits || Is(state, Graph::AnimPipeOrStateGraph_TransientState);
	const bool blends = !stays && blend.duration > 0.f && HasPose(); // not from the pose of the model
	if (active && (stays || blends) && !blending)
		blending = std::make_unique<Blending>(run);

	if (stays) {
		if (active)
			Hold();
		else
			active = run.Bind();
		current = state;
		if (exits) // 0x460580
			run.Trigger(StateTrigger(state), true);
		else
			time = 0.f;
		return;
	}

	IAnimGraphNode *const next = Node(state);
	time = (blend.start - blend.duration) * 100.f;
	if (!active || !blends) {
		Release();
		next->Activate(instance, time);
		active = next;
	} else {
		// A node cannot run twice, so it freezes if it blends into itself
		if (active == &blending->interp || blend.freezeOld || next == newNode || !newNode)
			Hold();
		else
			oldNode = newNode;
		next->Activate(instance, time);
		IAnimGraphNode *shown = next;
		if (blend.freezeNew) {
			run.Capture(*next, blending->newPose.pose);
			shown = &blending->newPose;
		}
		blending->interp.Start(active, shown, blend.duration * 100.f);
		active = &blending->interp;
	}
	newNode = next;
	current = state;
}

void AnimStateGraph::EndBlend() { // 0x4641B0
	if (!IsBlending() || !blending->interp.IsDone())
		return;
	if (oldNode)
		oldNode->Deactivate(run.component.instance);
	oldNode = nullptr;
	active = newNode;
}

bool AnimStateGraph::IsBlending() const {
	return blending && active == &blending->interp;
}

void AnimStateGraph::Activate(Instance*, float at) { // 0x4651F0
	if (users++) // through another wire
		return;
	const uint32_t start = graph.primaryOutputIndex;
	time = 0.f;
	current = start;
	if (Is(start, Graph::AnimPipeOrStateGraph_TransientState)) {
		active = run.Bind();
		const AnimBlend none;
		Take(0, &none);
		return;
	}
	active = newNode = Node(start);
	active->Activate(run.component.instance, at);
	if (Is(start, Graph::AnimPipeOrStateGraph_Exit))
		run.Trigger(StateTrigger(start), true);
}

void AnimStateGraph::Deactivate(Instance*) { // 0x464300
	if (!users || --users)
		return;
	Release();
	active = nullptr;
	current = -1;
}

float AnimStateGraph::GetNextSyncPoint(AnimSyncInfoData *sync) { // 0x4650B0
	if (current < 0)
		return FLT_MAX;
	Take(0, nullptr);
	return active->GetNextSyncPoint(sync);
}

void AnimStateGraph::GetSyncInfo(AnimSyncInfoData *sync, float *elapsedOut, float *durationOut) { // 0x465120
	*elapsedOut = *durationOut = 0.f;
	if (active)
		active->GetSyncInfo(sync, elapsedOut, durationOut);
}

void AnimStateGraph::Update(AnimUpdateData *data) { // 0x4644A0
	if (current < 0 || updated == run.step)
		return;
	updated = run.step;
	time += data->dt;
	EndBlend();
	active->Update(data);
}

void AnimStateGraph::PrePhysics(AnimContextData *data) {
	if (active)
		active->PrePhysics(data);
}

bool AnimStateGraph::TriggerTransition(Instance *instance, int16_t trigger) { // 0x464CA0
	if (current < 0)
		return false;
	return Take(trigger, nullptr) || (newNode && newNode->TriggerTransition(instance, trigger));
}

bool AnimStateGraph::HasPose() {
	return IsBlending() ? newNode->HasPose() : active && active->HasPose();
}

}
