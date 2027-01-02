#pragma once
#include <cstdint>
#include <memory>
#include <unordered_map>
#include <vector>
#include "cdc/dtp/animationpipelinegraph.h"
#include "cdc/dtp/animationstategraph.h"
#include "cdc/dtp/animgraphcommon.h"
#include "cdcAnim/AnimGraph.h"
#include "cdcMath/Math.h"

namespace dtp {
struct AnimEntry;
struct FragmentNode;
}

namespace cdc {

struct Object;
struct Occupation;

class AnimComponentV2;
class AnimPose;
class AnimStateGraph;
class IAnimGraphNode;

// What a node plays
struct AnimAnswer {
	int32_t animation = -1; // none if negative
	uint32_t list = 0; // 1 for the library of the object, else its own animations
	int8_t loop = -1; // 0 or 1, else the node decides
	uint32_t object = 0; // number of another one that has the animations or the library, 0 for none
};

// The game behind a graph
class AnimGraphHost {
public:
	virtual ~AnimGraphHost() = default;
	// Whether a condition that is not one of the engine holds, before it is negated. -1 if that
	// is not known, then nothing depends on it. `seconds` is how long the graph is in its state.
	virtual int Condition(const dtp::AnimStateGraph::Edge& edge, const dtp::TransitionCondition& condition, float seconds) = 0;
	virtual void Taken(const dtp::AnimStateGraph::Edge& edge) = 0; // message 5
	// What a dynamic fragment plays, false without an answer. Message 0x7D2
	virtual bool Animation(uint32_t slot, AnimAnswer& answer) = 0;
	virtual AnimGraphChoice Standing() = 0; // see AnimGraph_Choose
	// What a character does while nothing happens, null without. It stays as it is
	virtual std::shared_ptr<const Occupation> Occupied(bool& otherSex) { return nullptr; } // can change at any time
	// Whether somebody is where their occupation belongs. It begins with how people arrive (sit down), except
	// for those who are there already. Those who are away stand in the usual way.
	enum class Place { Away, Arrived, There };
	virtual Place AtPlace() { return Place::Arrived; }
	virtual const Object *Loaded(uint32_t object) { return nullptr; } // see AnimAnswer
	virtual bool Walking(AnimAnswer& answer) { return false; } // whether they walk now, and with what
	virtual uint32_t Crouching() { return 0; } // number of the weapon that somebody hides with behind low cover, 0 if they stand
};

// A pipeline that is running, and the wires that its inputs lead to
struct AnimGraphScope {
	const dtp::AnimGraphNode *pipeline;
	const dtp::AnimGraphRootRef *ref; // the graph of the object or the hosted one, for its settings
	AnimGraphScope *outer; // the pipeline that has this one in a node, null without
	uint32_t node; // that one
	uint32_t depth;
	std::unordered_map<uint64_t, IAnimGraphNode*> nodes; // by index and output. Null while they are made
};

// Runs the animation state graph of an instance. The graph is data that has to stay loaded, but
// its animations may go at any time. Nodes are made when a state is entered for the first time.
class AnimGraphRun {
public:
	static constexpr uint32_t numVariables = 0x86; // the others are not of the instance, 0x45D8C0
	static constexpr uint32_t maxTriggers = 10;
	static constexpr uint32_t maxDepth = 64; // of graphs in graphs, which can refer to each other
	static constexpr uint32_t maxNodes = 4096;

	AnimGraphRun(AnimComponentV2& component, const dtp::ObjectBaseData& data, AnimGraphHost& host);
	~AnimGraphRun();
	AnimGraphRun(const AnimGraphRun&) = delete;
	AnimGraphRun& operator=(const AnimGraphRun&) = delete;

	void Start(); // enters the first state, once. The other functions do it if necessary
	void Update(float frames, float timeScale); // frames of 1/30 s
	// Whether the graph took a transition. A trigger that is sent while the graph runs waits
	// for the end of the step and gives false. 0x45DED0
	bool Trigger(int16_t trigger, bool again = false);
	bool HasPose(); // whether there is an animation, else the pose is that of the model
	// Variables are ignored if there is none of the number. Those that are not set are zero
	void SetVariable(uint32_t variable, float value);
	void SetVector(uint32_t variable, VectorArg value);
	float GetNumber(uint32_t variable) const { return variable < variables.size() ? variables[variable] : 0.f; }
	bool GetVector(uint32_t variable, Vector& value) const; // false if it is not set

	// For nodes and state graphs
	AnimComponentV2& component;
	const dtp::ObjectBaseData& data;
	AnimGraphHost& host;
	AnimStateGraph *root = nullptr; // null if the object has no usable graph
	bool character = false; // see AnimPose::KeepBindOffsets
	uint32_t step = 0; // of Update. Nodes with several outputs go on once in each
	float crouched = 0.f; // how far a character is down behind low cover, 0 to 1
	uint32_t movementStep = ~0u; // the last one in which the movement of a character was shown

	void Capture(IAnimGraphNode& node, AnimPose& pose); // the pose of a node
	bool CopyPose(AnimPose& pose); // the last one of the instance, false without
	// These return null if there is no pose or the graph is malformed
	AnimStateGraph *StateGraph(const dtp::AnimStateGraph *graph, const dtp::AnimGraphRootRef& ref, AnimGraphScope *outer, uint32_t node, uint32_t depth);
	IAnimGraphNode *Pipeline(const dtp::AnimGraphNode *graph, const dtp::AnimGraphRootRef& ref, AnimGraphScope *outer, uint32_t node, uint32_t depth, uint32_t output = 0);
	IAnimGraphNode *Fragment(const dtp::FragmentNode *fragment, const dtp::AnimGraphRootRef& ref, bool dynamic);
	IAnimGraphNode *Bind(); // the pose of the model, for states without one
	int Variable(const dtp::TransitionCondition& condition) const; // of types 3 and 4, -1 if there is none
	static bool Compare(float value, uint32_t comparison, float with); // 0x465320
	const dtp::AnimEntry *Entry(const AnimAnswer& answer) const; // null without
	// The entry of a node in the settings of its graph, null if it leaves them. x86 does not check it
	static const uint8_t *Setting(const dtp::AnimGraphRootRef& ref, uint32_t offset, uint32_t size);
	static float Random(); // 0 to 1, the same ones in every run of the game
	static void Report(const char *what, const char *name = ""); // once each

private:
	std::vector<std::unique_ptr<IAnimGraphNode>> nodes;
	std::vector<std::unique_ptr<AnimGraphScope>> scopes;
	std::vector<float> variables; // empty as long as all are zero
	std::unordered_map<uint32_t, Vector> vectors;
	IAnimGraphNode *bind = nullptr;
	int16_t queue[maxTriggers];
	uint32_t numQueued = 0;
	uint32_t making = 0; // nodes inside each other
	bool started = false, running = false, runAgain = false;

	template<class T> T *Add(std::unique_ptr<T> node);
	bool Flush();
	IAnimGraphNode *Wired(AnimGraphScope& scope, uint32_t node, uint32_t input);
	const dtp::AnimGraphNode::Binding *Bound(const AnimGraphScope& scope, uint32_t node, uint32_t input);
	IAnimGraphNode *LookAt(AnimGraphScope& scope, uint32_t node);
	IAnimGraphNode *Face(AnimGraphScope& scope, uint32_t node);
	IAnimGraphNode *Make(AnimGraphScope& scope, uint32_t node, uint32_t output);
	IAnimGraphNode *Standing();
};

}
