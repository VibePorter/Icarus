#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <random>
#include <set>
#include <string>
#include "AnimGraphRun.h"
#include "AnimComponentV2.h"
#include "AnimData.h"
#include "AnimPoseNode.h"
#include "AnimStateGraph.h"
#include "AnimNodes/AnimFaceFxNode.h"
#include "AnimNodes/AnimGraphFragmentNode.h"
#include "AnimNodes/AnimCrouchNode.h"
#include "AnimNodes/AnimMovementNode.h"
#include "AnimNodes/AnimOccupationNode.h"
#include "cdc/dtp/animation.h"
#include "cdc/dtp/npcmovement.h"
#include "cdc/dtp/objectbasedata.h"
#include "cdcWorld/cdcWorldTypes.h"
#include "cdcWorld/Instance.h"
#include "cdcResource/CharacterData.h"
#include "cdcWorld/Object.h"
#include "game/Animation/AnimNodes/AnimAdditiveLookAtNode.h"

namespace cdc {
namespace {

constexpr uint32_t outside = ~0u; // the node index of the inputs and outputs of a pipeline

struct BindPoseNode : AnimPipelineNode {
	explicit BindPoseNode(AnimComponentV2 *ac) : AnimPipelineNode(ac, 0, false) {}
	void PrePhysics(AnimContextData *data) override {
		if (!data->pose->clearedByFragment)
			data->pose->SetBind(data->model->GetSegmentList(), data->model->oldNumSegments);
	}
};

}

void AnimGraphRun::Report(const char *what, const char *name) {
	static std::set<std::string> known;
	if (known.insert(std::string(what) + name).second)
		fprintf(stderr, "Animation graph: %s%s, also in other objects\n", what, name);
}

float AnimGraphRun::Random() {
	static std::minstd_rand random;
	return float(random() - random.min()) / float(random.max() - random.min());
}

AnimGraphRun::AnimGraphRun(AnimComponentV2& component, const dtp::ObjectBaseData& data, AnimGraphHost& host) :
	component(component), data(data), host(host)
{
	if (data.hasAnimGraph && data.pAnimGraph)
		root = StateGraph(data.pAnimGraph->graph, *data.pAnimGraph, nullptr, 0, 0);
}

AnimGraphRun::~AnimGraphRun() = default;

template<class T> T *AnimGraphRun::Add(std::unique_ptr<T> node) {
	T *added = node.get();
	nodes.push_back(std::move(node));
	return added;
}

void AnimGraphRun::Start() {
	if (started || !root)
		return;
	started = running = true;
	root->Activate(component.instance, 0.f);
	Flush();
	running = false;
}

bool AnimGraphRun::Trigger(int16_t trigger, bool again) {
	if (running) {
		if (numQueued < maxTriggers)
			queue[numQueued++] = trigger;
		else
			Report("too many triggers at once, the last ones are ignored");
		runAgain |= again;
		return false;
	}
	if (!root)
		return false;
	Start();
	running = true;
	bool taken = root->TriggerTransition(component.instance, trigger);
	taken |= Flush();
	running = false;
	return taken;
}

// 0x45D9A0. Includes the triggers that are sent meanwhile, but no more than fit in the queue.
bool AnimGraphRun::Flush() {
	bool taken = false;
	for (uint32_t i = 0; i < numQueued; i++)
		taken |= root->TriggerTransition(component.instance, queue[i]);
	numQueued = 0;
	return taken;
}

// 0x45E8A0. The step ends early where an animation or a blend does, so that the transition which
// follows gets the rest of the time.
void AnimGraphRun::Update(float frames, float timeScale) {
	if (!root)
		return;
	Start();
	float left = timeScale * frames * 100.f;
	if (!(left > 1e-5f)) // paused
		return;
	uint32_t steps = 2 * uint32_t(std::clamp(frames + 0.5f, 0.f, 500.f)) + 10;
	AnimSyncInfoData sync {&component, left};
	AnimUpdateData update {
		.instance = component.instance,
		.dt = 0.f,
		.ptr8 = nullptr,
		.floatC = 0.f,
		.weight = 1.f,
		.updateFlags = 0x10
	};
	running = true;
	for (bool goOn = true; goOn && steps; steps--) {
		runAgain = false;
		sync.advance = left;
		const float next = std::max(root->GetNextSyncPoint(&sync), 0.f);
		goOn = left > next && steps > 1;
		update.dt = goOn ? next : left;
		left -= update.dt;
		step++;
		root->Update(&update);
		if (Flush() || runAgain)
			goOn = true;
	}
	running = false;
}

bool AnimGraphRun::HasPose() {
	return started && root->HasPose();
}

void AnimGraphRun::SetVariable(uint32_t variable, float value) {
	if (variable >= numVariables)
		return;
	if (variables.empty())
		variables.resize(numVariables);
	variables[variable] = value;
}

void AnimGraphRun::SetVector(uint32_t variable, VectorArg value) {
	if (variable < numVariables)
		vectors[variable] = value;
}

bool AnimGraphRun::GetVector(uint32_t variable, Vector& value) const {
	const auto it = vectors.find(variable);
	if (it == vectors.end())
		return false;
	value = it->second;
	return true;
}

// 0x46549E, 0x4654E1. Unset variables are zero (0x45D770).
int AnimGraphRun::Variable(const dtp::TransitionCondition& condition) const {
	if (condition.variable >= numVariables) {
		Report("a condition on a global variable is not implemented");
		return -1;
	}
	const float value = variables.empty() ? 0.f : variables[condition.variable];
	return condition.type == 4 ? value != 0.f : Compare(value, condition.comparison, condition.compare);
}

bool AnimGraphRun::Compare(float value, uint32_t comparison, float with) {
	switch (comparison) {
	case 0: return value < with;
	case 1: return value <= with;
	case 2: return value == with;
	case 3: return value >= with;
	case 4: return value > with;
	default: return false;
	}
}

void AnimGraphRun::Capture(IAnimGraphNode& node, AnimPose& pose) {
	dtp::Model *model = component.model;
	pose.AllocSegs(model->oldNumSegments, component.instance, 1);
	pose.ClearSegValues(1.f);
	AnimContextData data {component.instance, model, nullptr, 1.f, &pose};
	node.PrePhysics(&data);
	if (character)
		pose.KeepBindOffsets(model->GetSegmentList(), model->oldNumSegments);
}

bool AnimGraphRun::CopyPose(AnimPose& pose) {
	if (!component.poseNode || !component.poseNode->pose.buffer)
		return false;
	const AnimPose& last = component.poseNode->pose;
	pose.AllocSegs(last.buffer->numSegments, component.instance, 1);
	pose.ClearSegValues(1.f);
	pose.Mix(last, 1.f, last, 0.f);
	return true;
}

const dtp::AnimEntry *AnimGraphRun::Entry(const AnimAnswer& answer) const {
	if (answer.animation < 0)
		return nullptr;
	const uint32_t number = answer.animation;
	const Object *object = answer.object ? host.Loaded(answer.object) : component.instance->object;
	if (answer.list == 1) {
		const dtp::ObjectBaseData *owner = !answer.object ? &data : object ? object->dtpData : nullptr;
		const dtp::AnimLibrary *library = owner ? AnimGraph_Library(*owner) : nullptr;
		return library && library->animations && number < library->count ? library->animations + number : nullptr;
	}
	return object && object->animations && int64_t(number) < int64_t(object->numAnims) ? object->animations + number : nullptr;
}

const uint8_t *AnimGraphRun::Setting(const dtp::AnimGraphRootRef& ref, uint32_t offset, uint32_t size) {
	if (!ref.ext)
		return nullptr;
#ifdef ICARUS_NATIVE_RESOURCES
	if (offset > ref.extSize || size > ref.extSize - offset)
		return nullptr;
#endif
	return reinterpret_cast<const uint8_t*>(ref.ext) + offset;
}

// Making the nodes

IAnimGraphNode *AnimGraphRun::Bind() {
	if (!bind)
		bind = Add(std::make_unique<BindPoseNode>(&component));
	return bind;
}

AnimStateGraph *AnimGraphRun::StateGraph(const dtp::AnimStateGraph *graph, const dtp::AnimGraphRootRef& ref,
	AnimGraphScope *outer, uint32_t node, uint32_t depth)
{
	if (!graph || !graph->states || graph->primaryOutputIndex >= graph->numStates)
		return nullptr;
	if (depth >= maxDepth || nodes.size() >= maxNodes) {
		Report("too many graphs inside each other");
		return nullptr;
	}
	return Add(std::make_unique<AnimStateGraph>(*this, *graph, ref, outer, node, depth));
}

IAnimGraphNode *AnimGraphRun::Pipeline(const dtp::AnimGraphNode *graph, const dtp::AnimGraphRootRef& ref,
	AnimGraphScope *outer, uint32_t node, uint32_t depth, uint32_t output)
{
	if (!graph)
		return nullptr;
	if (depth >= maxDepth || scopes.size() >= maxNodes) {
		Report("too many graphs inside each other");
		return nullptr;
	}
	scopes.push_back(std::make_unique<AnimGraphScope>(AnimGraphScope {graph, &ref, outer, node, depth, {}}));
	return Wired(*scopes.back(), outside, output);
}

// What is connected to an input of a node, or to the output of the pipeline
IAnimGraphNode *AnimGraphRun::Wired(AnimGraphScope& scope, uint32_t node, uint32_t input) {
	const dtp::AnimGraphNode& graph = *scope.pipeline;
	for (uint32_t i = 0; graph.edges && i < graph.numEdges; i++) {
		const auto& edge = graph.edges[i];
		if (edge.dstNodeIndex != node || edge.dstNodeInputIndex != input)
			continue;
		if (edge.srcNodeIndex == outside) // an input of the pipeline
			return scope.outer ? Wired(*scope.outer, scope.node, edge.srcNodeOutputIndex) : nullptr;
		if (!graph.nodes || edge.srcNodeIndex >= graph.numNodes)
			return nullptr;
		const auto [made, isNew] = scope.nodes.try_emplace(uint64_t(edge.srcNodeIndex) << 32 | edge.srcNodeOutputIndex, nullptr);
		if (!isNew) // null if the wires go in a circle
			return made->second;
		if (making >= 4 * maxDepth || nodes.size() >= maxNodes) {
			Report("too many nodes");
			return nullptr;
		}
		making++;
		IAnimGraphNode *result = Make(scope, edge.srcNodeIndex, edge.srcNodeOutputIndex);
		making--;
		scope.nodes[uint64_t(edge.srcNodeIndex) << 32 | edge.srcNodeOutputIndex] = result; // others were added meanwhile
		return result;
	}
	return nullptr;
}

// Where the value of an input comes from, null if that is not known. Pipelines have a default for
// each of their inputs, for those that are not wired outside.
const dtp::AnimGraphNode::Binding *AnimGraphRun::Bound(const AnimGraphScope& scope, uint32_t node, uint32_t input) {
	const dtp::AnimGraphNode& graph = *scope.pipeline;
	for (uint32_t i = 0; graph.edges && i < graph.numEdges; i++) {
		const auto& edge = graph.edges[i];
		if (edge.dstNodeIndex != node || edge.dstNodeInputIndex != input)
			continue;
		if (edge.srcNodeIndex != outside) {
			Report("a node that gives a value is not implemented");
			return nullptr;
		}
		const uint32_t number = edge.srcNodeOutputIndex;
		if (const auto *outer = scope.outer ? Bound(*scope.outer, scope.node, number) : nullptr)
			return outer;
		return graph.bindings && number < graph.numInputs ? graph.bindings + number : nullptr;
	}
	return nullptr;
}

IAnimGraphNode *AnimGraphRun::LookAt(AnimGraphScope& scope, uint32_t node) {
	IAnimGraphNode *pose = Wired(scope, node, 0);
	const void *data = scope.pipeline->nodes[node].namedNodeData;
	if (!pose || !data)
		return pose;
	using Binding = dtp::AnimGraphNode::Binding;
	auto variable = [&](uint32_t input, uint32_t type) {
		const Binding *bound = Bound(scope, node, input);
		return bound && bound->type == type && bound->value ? bound->value : ~0u;
	};
	AnimAdditiveLookAtNode::Inputs inputs;
	inputs.enabled = variable(2, Binding::Bool);
	inputs.target = variable(3, Binding::Vector);
	inputs.yawGains = variable(4, Binding::Vector);
	inputs.pitchGains = variable(5, Binding::Vector);
	bool known = true;
	if (const Binding *bones = Bound(scope, node, 1)) {
		known = bones->type == Binding::Bones && !bones->value; // sets in variables do not exist here
		if (known)
			inputs.bones = AnimGraph_BoneSet(*component.instance->object, uint16_t(bones->constant[0]));
	}
	// 6 to 9 force angles, turn the bone and choose another one
	for (uint32_t input = 6; input < 10; input++)
		known &= !Bound(scope, node, input);

	struct { float yawEase, pitchEase; uint32_t bone, animations; } offsets; // the last two into the settings
	std::memcpy(&offsets, data, sizeof(offsets));
	const uint8_t *bone = Setting(*scope.ref, offsets.bone, 2);
	const uint8_t *animations = Setting(*scope.ref, offsets.animations, 9 * 4);
	if (!known || !bone || !animations) {
		Report("the settings of a node for looking are not usable");
		return pose;
	}
	AnimAdditiveLookAtNode::Settings settings {offsets.yawEase, offsets.pitchEase, 0, {}};
	std::memcpy(&settings.bone, bone, 2);
	for (uint32_t i = 0; i < 9; i++) {
		uint16_t pair[2]; // kind of the list, and the number in it
		std::memcpy(pair, animations + i * 4, 4);
		if (pair[0] <= 1 && pair[1] != 0xFFFF)
			settings.animations[i] = {pair[1], pair[0]};
	}
	return Add(std::make_unique<AnimAdditiveLookAtNode>(*this, pose, inputs, settings));
}

IAnimGraphNode *AnimGraphRun::Face(AnimGraphScope& scope, uint32_t node) {
	IAnimGraphNode *pose = Wired(scope, node, 0);
	const void *data = scope.pipeline->nodes[node].namedNodeData;
	if (!pose || !data || !component.instance->object->character || component.instance->object->character->face.bones.empty())
		return pose;
	AnimFaceFxNode::Settings settings {};
	bool known = true;
	std::memcpy(&settings.fade, data, 4);
	using Binding = dtp::AnimGraphNode::Binding;
	if (const Binding *weight = Bound(scope, node, 1)) {
		known &= weight->type == Binding::Number;
		if (weight->value)
			settings.weightVariable = weight->value;
		else
			std::memcpy(&settings.weight, weight->constant, 4);
	}
	if (const Binding *bones = Bound(scope, node, 2)) {
		known &= bones->type == Binding::Bones && !bones->value;
		if (known)
			settings.bones = AnimGraph_BoneSet(*component.instance->object, uint16_t(bones->constant[0]));
	}
	if (!known || !std::isfinite(settings.fade) || !std::isfinite(settings.weight)) {
		Report("the settings of a node for faces are not usable");
		return pose;
	}
	return Add(std::make_unique<AnimFaceFxNode>(*this, pose, settings));
}

IAnimGraphNode *AnimGraphRun::Make(AnimGraphScope& scope, uint32_t index, uint32_t output) {
	using Graph = dtp::AnimGraphNode;
	const auto& node = scope.pipeline->nodes[index];
	const uint32_t depth = scope.depth + 1;
	if (node.type4 == Graph::NodeTypeEnum_EmbeddedPipe)
		return Pipeline(static_cast<const Graph*>(node.data), *scope.ref, &scope, index, depth, output);
	if (node.type4 == Graph::NodeTypeEnum_EmbeddedState)
		return StateGraph(static_cast<const dtp::AnimStateGraph*>(node.data), *scope.ref, &scope, index, depth);
	const char *type = static_cast<const char*>(node.data);
	if ((node.type4 != Graph::NodeTypeEnum_AnimNode && node.type4 != Graph::NodeTypeEnum_CustomNode) || !type)
		return nullptr;
	const char *last = std::strrchr(type, '\\');
	const char *name = last ? last + 1 : type;
	auto is = [name](const char *other) { return !std::strcmp(name, other); };
	auto hosted = [&](uint32_t number) -> IAnimGraphNode* {
		if (number >= data.numHostedAnimGraphs || !data.pHostedAnimGraphs)
			return nullptr;
		// TODO: retail has every hosted graph once per instance, and nodes share it
		const dtp::AnimGraphRootRef& ref = data.pHostedAnimGraphs[number];
		return StateGraph(ref.graph, ref, &scope, index, depth);
	};

	if (is("Fragment.dtp") || is("DynamicFragment.dtp"))
		return Fragment(static_cast<const dtp::FragmentNode*>(node.namedNodeData), *scope.ref, is("DynamicFragment.dtp"));
	if (is("EmptyFragment.dtp") || is("DX3RagdollData.dtp")) // no pose
		return nullptr;
	if (is("AutoHosted.dtp") && node.namedNodeData) {
		uint32_t offset;
		std::memcpy(&offset, node.namedNodeData, 4);
		const uint8_t *number = Setting(*scope.ref, offset, 1);
		return number ? hosted(*number) : nullptr;
	}
	if (is("Hosted.dtp") && node.namedNodeData && character) { // it asks the game which graph to run
		uint32_t slot;
		std::memcpy(&slot, node.namedNodeData, 4);
		const dtp::NpcMovement *npc = AnimGraph_Movement(data);
		for (uint32_t i = 0; slot != 1 && npc && npc->slots && i < npc->numSlots; i++)
			if (npc->slots[i].slot == slot)
				return hosted(npc->slots[i].graph);
	}
	if (is("SmartMovement.dtp"))
		return Standing();
	if (is("AdditiveLookAt.dtp"))
		return LookAt(scope, index);
	if (is("FaceFxNode.dtp"))
		return Face(scope, index);
	// These do nothing as long as the value of another input is zero, which is the default (0x4642E0).
	// Mostly the game sets it, for walking and cover. Nothing does here. 0x471610, 0x471ED0
	if ((is("Mirror.dtp") && !Wired(scope, index, 1)) || (is("OverlayPose.dtp") && !Wired(scope, index, 3)))
		return Wired(scope, index, 0);
	// The others change or mix poses, which is not done yet. This is the input they start from
	Report("the effect of a node is not implemented: ", name);
	return Wired(scope, index, is("Ragdoll.dtp") || is("AnimDrivenRagdoll.dtp") ? 1 : 0);
}

IAnimGraphNode *AnimGraphRun::Fragment(const dtp::FragmentNode *fragment, const dtp::AnimGraphRootRef& ref, bool dynamic) {
	return fragment ? Add(std::make_unique<AnimGraphFragmentNode>(*this, *fragment, ref, dynamic)) : nullptr;
}

// It mixes the poses for walking, which the game chooses (0x76A8E0, 0x73FB00). Here there are two,
// for standing and walking straight on.
IAnimGraphNode *AnimGraphRun::Standing() {
	const AnimGraphChoice choice = host.Standing();
	if (choice.animation < 0) {
		Report("a character has no known pose for standing");
		return nullptr;
	}
	auto *movement = Add(std::make_unique<AnimGraphFragmentNode>(*this, AnimAnswer {choice.animation, choice.list, 1}, choice.speed));
	IAnimGraphNode *standing = movement;
	if (choice.pose >= 0) {
		auto *pose = Add(std::make_unique<AnimGraphFragmentNode>(*this, AnimAnswer {choice.pose, choice.poseList, 1}, 1.f));
		standing = Add(std::make_unique<AnimStandingNode>(&component, pose, movement));
	}
	standing = Add(std::make_unique<AnimOccupationNode>(*this, standing));
	return Add(std::make_unique<AnimCrouchNode>(*this, Add(std::make_unique<AnimMovementNode>(*this, standing))));
}

}
