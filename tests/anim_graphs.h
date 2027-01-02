#pragma once
#include "cdc/dtp/animation.h"
#include "cdc/dtp/animgamedata.h"
#include "cdc/dtp/animnodes/fragment.h"
#include "cdc/dtp/objectbasedata.h"
#include "cdcAnim/AnimComponentV2.h"
#include "cdcAnim/AnimData.h"
#include "cdcAnim/AnimGraphGame.h"
#include "cdcAnim/AnimPoseNode.h"
#include "cdcAnim/AnimStateGraph.h"
#include "cdcAnim/AnimTransition.h"
#include "cdcKit/Animation/anitracker.h"
#include "cdcMath/MathUtil.h"
#include "cdcMath/VectorInlines.h"
#include "cdcWorld/Instance.h"
#include "cdcWorld/Object.h"
#include "cdcWorld/cdcWorldTypes.h"
#include <cfloat>
#include <cmath>
#include <deque>
#include <map>
#include <vector>

// Animation graphs that run, from graphs in memory. Part of anim.cpp.
namespace running {
using dtp::AnimGraphNode;
using dtp::AnimStateGraph;
using Edge = AnimStateGraph::Edge;
using Type = AnimStateGraph::AnimPipeOrStateGraph;

constexpr Type PIPE = AnimStateGraph::AnimPipeOrStateGraph_AnimPipe, GRAPH = AnimStateGraph::AnimPipeOrStateGraph_StateGraph,
               TRANSIENT = AnimStateGraph::AnimPipeOrStateGraph_TransientState, EXIT = AnimStateGraph::AnimPipeOrStateGraph_Exit,
               FRAGMENT = AnimStateGraph::AnimPipeOrStateGraph_Fragment, EMPTY = AnimStateGraph::AnimPipeOrStateGraph_Empty;
constexpr uint32_t OUT = ~0u, NONE = ~0u;
constexpr float BIND = 200;
constexpr uint32_t FIRST = 0x100; // ID of the first animation

// An animation that keeps bone 1 at a place. One frame of 1/30 s for each of its keys.
struct Clip {
    uint16_t bones[1] {20}, masks[2] {0, 0x10}, lengths[1] {1};
    float values[2];
    uint32_t handle;

    Clip(uint32_t id, int16_t keys, float x, bool movement = false) : values {0, x} {
        handle = ANITRACKER_AllocateAnimation(new char[sizeof(AnimFragment)], sizeof(AnimFragment), id);
        AnimFragment& f = *aniTracker[handle].animationData;
        f = {};
        f.mAnimID = int16_t(id), f.mKeyCount = keys, f.mTimePerKey = 100, f.mSegmentCount = 1, f.mHasSubtractedFrame = movement;
        f.mBoneIDsDataPtr = bones, f.mSegKeyListPtr = masks, f.mLengthDataPtr = lengths, f.mValueDataPtr = values;
    }
    ~Clip() { free(); }
    Clip(const Clip&) = delete;
    void free() { if (handle != NONE) ANITRACKER_FreeAnimation(handle); handle = NONE; }
};

// Answers what a test sets
struct Host : AnimGraphHost {
    int holds = 0;
    float seconds = -1;
    std::vector<uint32_t> taken;
    AnimAnswer answer;
    bool answers = false;
    AnimGraphChoice standing;
    int Condition(const Edge&, const dtp::TransitionCondition&, float time) override { seconds = time; return holds; }
    void Taken(const Edge& edge) override { taken.push_back(edge.id); }
    bool Animation(uint32_t slot, AnimAnswer& out) override { CHECK(slot == 0xB); if (answers) out = answer; return answers; }
    AnimGraphChoice Standing() override { return standing; }
};

// A state graph that is built step by step. Its lists keep their addresses.
struct States {
    dtp::AnimStateGraph graph {};
    std::vector<AnimStateGraph::State> states;
    std::vector<Edge> edges;
    std::deque<dtp::FragmentNode> fragments;
    std::deque<int16_t> numbers;
    std::deque<std::vector<dtp::TransitionCondition>> conditions;
    std::deque<std::vector<Edge::ConditionalAndGroup>> groups;

    uint32_t add(Type type, void* data = nullptr) { states.push_back({0, type, data}); return uint32_t(states.size() - 1); }
    uint32_t transient(int16_t trigger = 0) { numbers.push_back(trigger); return add(TRANSIENT, &numbers.back()); }
    uint32_t exit(int16_t trigger) { numbers.push_back(trigger); return add(EXIT, &numbers.back()); }
    // Animation `number` of the object, see World::settings
    dtp::FragmentNode& play(uint32_t number, bool loop = true) {
        auto& f = fragments.emplace_back();
        f = {};
        f.extIndex = number * 4, f.m_loopMode = loop ? 0x101 : 0x100, f.m_playspeed = 1;
        add(FRAGMENT, &f);
        return f;
    }
    Edge& edge(uint32_t from, uint32_t to, int16_t trigger, float duration = 0, float start = 0) {
        Edge& e = edges.emplace_back();
        e = {};
        e.fromIndex = from, e.toIndex = to, e.enabled_maybe8 = 1, e.trigger_maybe10 = uint16_t(trigger), e.freezeOld = 1;
        e.blendDuration = duration, e.blendStart = start, e.id = uint32_t(edges.size() - 1);
        return e;
    }
    // Any of the lists has to hold as a whole
    void when(uint32_t edge, std::initializer_list<std::vector<dtp::TransitionCondition>> any) {
        auto& list = groups.emplace_back();
        for (const auto& all : any) {
            conditions.push_back(all);
            list.push_back({conditions.back().data(), uint32_t(all.size())});
        }
        edges[edge].conditionGroups28 = list.data(), edges[edge].NumConditionGroups2C = uint32_t(list.size());
    }
    dtp::AnimStateGraph* finish(uint32_t start = 0) {
        graph.states = states.data(), graph.numStates = uint32_t(states.size());
        graph.edges = edges.data(), graph.numEdges = uint32_t(edges.size());
        graph.primaryOutputIndex = start;
        return &graph;
    }
};

static dtp::TransitionCondition condition(uint32_t type, uint32_t comparison = 0, float value = 0, bool negate = false) {
    dtp::TransitionCondition c {};
    c.type = type, c.negate = negate;
    if (type <= 2) c.timeComparison = comparison, c.time = value;
    if (type == 3) c.comparison = comparison, c.compare = value;
    return c;
}

// An object with the animations 0 to 7. Its settings name them one after the other: number n is at n * 4
struct World {
    Segment segments[2] {};
    dtp::BoneMapEntry entries[1] {{20, 1}};
    dtp::BoneMap bones {1, 0, entries};
    dtp::Model model {};
    dtp::AnimEntry animations[8] {};
    uint16_t settings[36]; // from byte 32 on those of a node that looks somewhere: its bone and nine directions
    dtp::AnimGraphRootRef ref {};
    dtp::ObjectBaseData data {};
    Object object {};
    alignas(Instance) char storage[sizeof(Instance)] {}; // only a few members are used
    Instance* instance = reinterpret_cast<Instance*>(storage);

    explicit World(dtp::AnimStateGraph* graph, uint16_t family = 0) {
        segments[1].pivot = {BIND, 0, 0, 0};
        segments[0].parent = ~0u, segments[1].parent = 0;
        model.oldNumSegments = 2, model.oldSegmentList = segments, model.boneMap = &bones;
        for (uint16_t i = 0; i < 8; ++i) animations[i].animID = FIRST + i, settings[i * 2] = 0, settings[i * 2 + 1] = i;
        settings[16] = settings[17] = 0;
        for (uint32_t i = 0; i < 9; ++i) settings[18 + i * 2] = 0, settings[19 + i * 2] = i == 3 ? 2 : i == 5 ? 3 : 0xFFFF;
        ref.graph = graph, ref.ext = reinterpret_cast<dtp::AnimGraphExt*>(settings);
#ifdef ICARUS_NATIVE_RESOURCES
        ref.extSize = sizeof settings;
#endif
        data.hasAnimGraph = 1, data.pAnimGraph = &ref;
        object.animations = animations, object.numAnims = 8, object.dtpData = &data;
        instance->object = &object, instance->objectFamilyId = family;
    }
};

struct Runner : World {
    Host host;
    AnimComponentV2 component;
    AnimGraphRun run;
    AnimPose pose;

    explicit Runner(dtp::AnimStateGraph* graph) : World(graph), component(instance), run((component.model = &model, component), data, host) { run.Start(); }
    int32_t state() const { return run.root->GetState(); }
    float x() { run.Capture(*run.root, pose); return pose.buffer->segments[1].trans.x; } // where bone 1 is
    void step(float frames) { run.Update(frames, 1); }
    float elapsed() { // frames
        float time, duration;
        AnimSyncInfoData sync {&component, 0};
        run.root->GetSyncInfo(&sync, &time, &duration);
        return time / 100;
    }
};

static void balanced(const std::function<void()>& test) {
    const auto blocks = heapBlocks;
    test();
    CHECK(heapBlocks == blocks);
}

static void starts() {
    Clip a(FIRST, 10, 10), b(FIRST + 1, 10, 20);
    { // the state that the graph names, and only what a state plays is made
        States g;
        g.play(0), g.play(1);
        Runner r(g.finish(1));
        CHECK(r.state() == 1 && r.run.HasPose() && near(r.x(), 20));
        CHECK(!r.run.Trigger(1) && r.host.taken.empty());
        r.step(3);
        CHECK(near(r.elapsed(), 3));
        r.step(0); // paused
        CHECK(near(r.elapsed(), 3));
        r.run.Update(3, .5f);
        CHECK(near(r.elapsed(), 4.5f));
        r.step(8); // repeats
        CHECK(near(r.elapsed(), 2.5f));
    }
    { // no pose: the one of the model
        States g;
        g.play(5), g.add(EMPTY), g.add(PIPE), g.add(GRAPH), g.add(FRAGMENT);
        for (uint32_t i = 0; i < 5; ++i) {
            Runner r(g.finish(i));
            CHECK(r.state() == int32_t(i) && !r.run.HasPose() && near(r.x(), BIND));
            r.step(1);
        }
    }
    { // Transient states pass on at once, the first transition that fits counts
        States g;
        g.transient(), g.transient(), g.play(0), g.play(1);
        g.edge(0, 1, 0), g.edge(1, 2, 7), g.edge(1, 3, 0), g.edge(1, 2, 0);
        Runner r(g.finish());
        CHECK(r.state() == 3 && r.host.taken == std::vector<uint32_t>({0, 2}));
    }
    { // or by the trigger that they have themselves, if there is no other way
        States g;
        g.transient(9), g.play(0), g.play(1);
        g.edge(0, 1, 9), g.edge(0, 2, 0);
        CHECK(Runner(g.finish()).state() == 2);
        g.edges[1].enabled_maybe8 = 0;
        CHECK(Runner(g.finish()).state() == 1);
    }
    { // They wait if they lead nowhere yet
        States g;
        g.transient(), g.play(0);
        g.edge(0, 1, 0);
        g.when(0, {{condition(0, 3, 5)}});
        Runner r(g.finish());
        CHECK(r.state() == 0 && !r.run.HasPose() && near(r.x(), BIND));
        for (int i = 0; i < 4; ++i) r.step(1);
        CHECK(r.state() == 0);
        for (int i = 0; i < 2; ++i) r.step(1);
        CHECK(r.state() == 1 && near(r.x(), 10));
    }
    { // In a circle: nothing changes
        States g;
        g.transient(), g.transient(), g.play(0);
        g.edge(0, 1, 0), g.edge(1, 0, 0), g.edge(2, 0, 4);
        Runner stuck(g.finish());
        CHECK(stuck.state() == 0 && !stuck.run.HasPose() && stuck.host.taken.empty());
        stuck.step(2);
        Runner r(g.finish(2));
        CHECK(!r.run.Trigger(4) && r.state() == 2 && near(r.x(), 10) && r.host.taken.empty());
    }
    { // States that lead to each other without a trigger take turns with each step
        States g;
        g.play(0), g.play(1);
        g.edge(0, 1, 0), g.edge(1, 0, 0);
        Runner r(g.finish());
        for (uint32_t i = 1; i < 5; ++i) {
            r.step(1);
            CHECK(r.host.taken.size() == i && r.state() == int32_t(i % 2));
        }
    }
}

static void conditions() {
    Clip a(FIRST, 10, 10), b(FIRST + 1, 10, 20);
    CHECK(AnimGraphRun::Compare(1, 0, 2) && !AnimGraphRun::Compare(2, 0, 2) && AnimGraphRun::Compare(2, 1, 2) && AnimGraphRun::Compare(2, 2, 2));
    CHECK(AnimGraphRun::Compare(2, 3, 2) && !AnimGraphRun::Compare(2, 4, 2) && AnimGraphRun::Compare(3, 4, 2) && !AnimGraphRun::Compare(1, 5, 1));
    // Whether trigger 1 leads on after `frames`
    auto passes = [](std::initializer_list<std::vector<dtp::TransitionCondition>> any, float frames = 0, const std::function<void(Runner&)>& set = {}) {
        States g;
        g.play(0), g.play(1);
        g.edge(0, 1, 1).toIndex = 1;
        g.when(0, any);
        Runner r(g.finish());
        if (set) set(r);
        r.step(frames);
        const bool taken = r.run.Trigger(1);
        CHECK(r.state() == int32_t(taken));
        return taken;
    };
    const auto yes = condition(0, 0, 100), no = condition(0, 4, 100);
    CHECK(passes({{yes}}) && !passes({{no}}) && passes({{yes, yes}}) && !passes({{yes, no}}) && !passes({{no, yes}}));
    CHECK(passes({{no}, {yes}}) && passes({{yes, no}, {yes}}) && !passes({{no}, {yes, no}}) && passes({{}}));
    CHECK(!passes({{condition(0, 0, 100, true)}}) && passes({{condition(0, 4, 100, true)}}));

    // Time in the state, time in the animation, and the part of it in percent
    CHECK(!passes({{condition(0, 4, 12)}}, 11) && passes({{condition(0, 4, 12)}}, 13));
    CHECK(!passes({{condition(1, 4, 4)}}, 13) && passes({{condition(1, 4, 4)}}, 15)); // it has repeated
    CHECK(!passes({{condition(2, 3, 50)}}, 4) && passes({{condition(2, 3, 50)}}, 6));

    // Variables, and the global ones that nothing here has
    auto variable = [](uint32_t type, uint32_t number, uint32_t comparison = 0, float value = 0, bool negate = false) {
        auto c = condition(type, comparison, value, negate);
        c.variable = number;
        return c;
    };
    auto set = [](Runner& r) { r.run.SetVariable(0x85, 3); r.run.SetVariable(0x86, 3); };
    CHECK(!passes({{variable(4, 0x85)}}) && passes({{variable(4, 0x85)}}, 0, set) && passes({{variable(4, 0x85, 0, 0, true)}}));
    CHECK(passes({{variable(3, 0x85, 0, 1)}}) && !passes({{variable(3, 0x85, 0, 1)}}, 0, set) && passes({{variable(3, 0x85, 4, 2)}}, 0, set));
    for (bool negate : {false, true}) CHECK(!passes({{variable(4, 0x86, 0, 0, negate)}}, 0, set) && !passes({{variable(3, 0x86, 2, 0, negate)}}));

    // The game answers the others. Without an answer the negated one does not hold either
    for (int answer : {0, 1, -1})
        for (bool negate : {false, true}) {
            float seconds = 0;
            const bool taken = passes({{condition(0xB, 0, 0, negate)}}, 15, [&](Runner& r) { r.host.holds = answer; seconds = r.host.seconds; });
            CHECK(taken == (answer >= 0 && (answer == 1) != negate));
        }
    States g;
    g.play(0), g.edge(0, 0, 1), g.when(0, {{condition(0xC)}});
    Runner r(g.finish());
    r.step(15);
    CHECK(!r.run.Trigger(1) && near(r.host.seconds, .5f));
}

static void triggers() {
    Clip a(FIRST, 10, 10), b(FIRST + 1, 10, 20), still(FIRST + 2, 1, 30);
    { // Numbers have a sign, and disabled transitions and ones to nowhere do not count
        States g;
        g.play(0), g.play(1), g.play(2);
        g.edge(0, 1, -5), g.edge(0, 2, 6).enabled_maybe8 = 0, g.edge(0, 9, 7), g.edge(0, 1, 7), g.edge(7, 1, 8), g.edge(1, 2, 7);
        Runner r(g.finish());
        CHECK(!r.run.Trigger(6) && !r.run.Trigger(8) && r.run.Trigger(-5) && r.state() == 1);
        CHECK(r.run.Trigger(7) && r.state() == 2 && near(r.x(), 30));
        r.step(100); // one frame has no end
        CHECK(r.state() == 2);
    }
    { // The end of an animation sends triggers, and the next one gets the rest of the time
        static const int16_t end[] {3, 4};
        States g;
        auto& f = g.play(0, false);
        f.m_endTriggers = end, f.m_endTriggerCount = 2;
        g.play(1), g.play(2);
        g.edge(0, 1, 4);
        Runner r(g.finish());
        r.step(9.5f);
        CHECK(r.state() == 0 && near(r.elapsed(), 9.5f));
        r.step(3);
        CHECK(r.state() == 1 && near(r.elapsed(), 2.5f));
        // It stays in the last frame, and says so once
        g.edges[0].trigger_maybe10 = 5;
        Runner stays(g.finish());
        stays.step(25);
        stays.step(25);
        CHECK(stays.state() == 0 && near(stays.elapsed(), 10) && near(stays.x(), 10));
        g.edges[0].trigger_maybe10 = 4, g.when(0, {{condition(0, 4, 15)}});
        Runner once(g.finish());
        once.step(25), once.step(25);
        CHECK(once.state() == 0);
        g.edges[0].NumConditionGroups2C = 0;
        // Unless the node must not send any... which the component always overrules
        g.edges[0].trigger_maybe10 = 4;
        g.fragments[0].m_triggerTransitionMode = 1;
        Runner overruled(g.finish());
        overruled.step(11);
        CHECK(overruled.state() == 1);
    }
    { // Each round of a repeated one sends others. At double speed there are two in ten frames
        static const int16_t loop[] {8};
        States g;
        auto& f = g.play(0);
        f.m_loopTriggers = loop, f.m_loopTriggerCount = 1, f.m_playspeed = 2;
        g.edge(0, 0, 8);
        Runner r(g.finish());
        r.step(4);
        CHECK(r.host.taken.empty() && near(r.elapsed(), 4));
        r.step(7);
        CHECK(r.host.taken.size() == 2 && near(r.elapsed(), 1));
        r.run.Update(1000, 1); // a long pause does not hang
        g.fragments[0].m_playspeed = 0;
        Runner stops(g.finish());
        stops.step(50);
        CHECK(stops.host.taken.empty());
    }
    { // More triggers at once than there is room for
        static const int16_t many[] {1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 2, 2};
        States g;
        auto& f = g.play(0, false);
        f.m_endTriggers = many, f.m_endTriggerCount = 12;
        g.play(1);
        g.edge(0, 1, 2);
        Runner r(g.finish());
        r.step(20);
        CHECK(r.state() == 0);
        f.m_endTriggerCount = 10;
    }
    { // Without a trigger a transition is taken as soon as its condition holds, first in the outer graph
        States inner, g;
        inner.play(0), inner.play(1);
        inner.edge(0, 1, 2);
        g.add(GRAPH, inner.finish()), g.play(2);
        g.edge(0, 1, 0), g.when(0, {{condition(0, 4, 5)}});
        g.edge(1, 0, 2);
        Runner r(g.finish());
        CHECK(r.run.Trigger(2) && r.state() == 0 && near(r.x(), 20)); // it reaches the graph inside
        for (int i = 0; i < 8; ++i) r.step(1);
        CHECK(r.state() == 1 && near(r.x(), 30));
        CHECK(r.run.Trigger(2) && r.state() == 0 && near(r.x(), 10)); // which starts again
    }
    { // An exit state tells the graph around it, and keeps the pose until that has moved on
        States inner, g;
        inner.play(0), inner.exit(12);
        inner.edge(0, 1, 11);
        g.add(GRAPH, inner.finish()), g.play(1);
        g.edge(0, 1, 13);
        Runner r(g.finish());
        CHECK(r.run.Trigger(11) && r.state() == 0 && near(r.x(), 10) && r.run.HasPose());
        r.step(3);
        CHECK(near(r.x(), 10));
        g.edges[0].trigger_maybe10 = 12;
        Runner leaves(g.finish());
        CHECK(leaves.run.Trigger(11) && leaves.state() == 1 && near(leaves.x(), 20));
    }
}

static void blends() {
    Clip a(FIRST, 40, 10), b(FIRST + 1, 40, 20), c(FIRST + 2, 40, 40);
    auto graph = [](States& g, float duration, float start = 0) {
        for (uint32_t i = 0; i < 3; ++i) g.play(i);
        for (uint32_t from = 0; from < 3; ++from)
            for (uint32_t to = 0; to < 3; ++to) g.edge(from, to, int16_t(to + 1), duration, start ? start : duration);
        g.play(6); // not loaded
        g.edge(0, 3, 4, duration, duration), g.edge(3, 0, 1, duration, duration);
        return g.finish();
    };
    for (bool freeze : {true, false}) {
        States g;
        graph(g, 10);
        g.edges[1].freezeOld = freeze;
        Runner r(&g.graph);
        r.step(5);
        CHECK(r.run.Trigger(2) && r.state() == 1 && r.run.root->IsBlending() && near(r.x(), 10));
        r.step(2.5f);
        CHECK(near(r.x(), 12.5f) && near(r.elapsed(), 2.5f)); // the time is that of the new state
        r.step(5);
        CHECK(near(r.x(), 17.5f));
        r.step(5);
        CHECK(near(r.x(), 20) && near(r.elapsed(), 12.5f));
        r.step(.1f);
        CHECK(!r.run.root->IsBlending() && near(r.x(), 20) && near(r.elapsed(), 12.6f));
    }
    for (bool freeze : {true, false}) { // The old state goes on during the blend, or not
        States inner, g;
        inner.play(0), inner.play(1);
        inner.edge(0, 1, 0), inner.when(0, {{condition(0, 3, 8)}});
        g.add(GRAPH, inner.finish()), g.play(2);
        g.edge(0, 1, 1, 10, 10).freezeOld = freeze;
        Runner r(g.finish());
        for (int i = 0; i < 5; ++i) r.step(1);
        CHECK(near(r.x(), 10) && r.run.Trigger(1));
        for (int i = 0; i < 5; ++i) r.step(1);
        CHECK(near(r.x(), freeze ? 25 : 30));
    }
    { // Interrupted twice: it goes on from the pose of the moment
        States g;
        Runner r(graph(g, 10));
        r.run.Trigger(2);
        r.step(5);
        r.run.Trigger(3);
        CHECK(near(r.x(), 15));
        r.step(5);
        CHECK(near(r.x(), 27.5f));
        r.run.Trigger(1);
        CHECK(near(r.x(), 27.5f));
        r.step(5);
        CHECK(near(r.x(), 18.75f));
        r.step(6);
        CHECK(near(r.x(), 10));
    }
    { // Into itself
        States g;
        Runner r(graph(g, 10));
        r.step(5);
        g.edges[0].freezeOld = 0;
        CHECK(r.run.Trigger(1) && near(r.elapsed(), 0) && near(r.x(), 10) && r.run.root->IsBlending());
        r.step(20);
        r.step(1);
        CHECK(!r.run.root->IsBlending() && near(r.x(), 10) && near(r.elapsed(), 21));
    }
    { // The new state can start later or earlier than at its beginning, and wait for the end of the blend
        States g;
        Runner r(graph(g, 10, 13));
        r.run.Trigger(2);
        r.step(1);
        CHECK(near(r.elapsed(), 4));
        g.edges[5].freezeNew = 1; // 1 to 2
        r.step(20);
        r.run.Trigger(3);
        r.step(5);
        CHECK(near(r.x(), 30));
        r.step(5);
        CHECK(near(r.x(), 40));
        r.step(1);
        r.step(1);
        CHECK(near(r.elapsed(), 5)); // it waited, and started at 3
        States early;
        Runner e(graph(early, 10, 5));
        e.run.Trigger(2);
        CHECK(near(e.elapsed(), -5) && near(e.x(), 10));
        e.step(8);
        CHECK(near(e.elapsed(), 3));
    }
    { // At once without a duration, and from or to the pose of the model
        States g;
        Runner r(graph(g, 0));
        CHECK(r.run.Trigger(2) && !r.run.root->IsBlending() && near(r.x(), 20));
        States h;
        Runner s(graph(h, 10));
        CHECK(s.run.Trigger(4) && !s.run.HasPose());
        s.step(20);
        CHECK(near(s.x(), BIND) && s.run.Trigger(1) && !s.run.root->IsBlending() && near(s.x(), 10));
    }
}

// Pipelines
static AnimGraphNode::Node node(AnimGraphNode::NodeTypeEnum type, const char* name, void* data = nullptr) {
    AnimGraphNode::Node n {};
    n.type4 = type, n.data = const_cast<char*>(name), n.namedNodeData = data;
    return n;
}
struct Pipeline {
    AnimGraphNode graph {};
    std::vector<AnimGraphNode::Node> nodes;
    std::vector<AnimGraphNode::Edge> edges;
    Pipeline(std::vector<AnimGraphNode::Node> n, std::vector<AnimGraphNode::Edge> e) : nodes(std::move(n)), edges(std::move(e)) {
        graph.nodes = nodes.data(), graph.numNodes = uint32_t(nodes.size()), graph.edges = edges.data(), graph.numEdges = uint32_t(edges.size());
    }
};

static void pipelines() {
    constexpr auto ANIM = AnimGraphNode::NodeTypeEnum_AnimNode, INNER = AnimGraphNode::NodeTypeEnum_EmbeddedPipe,
                   STATE = AnimGraphNode::NodeTypeEnum_EmbeddedState;
    const char *fragment = "cdc\\dtp\\animnodes\\Fragment.dtp", *dynamic = "dtp\\animnodes\\DynamicFragment.dtp",
               *ragdoll = "cdc\\dtp\\animnodes\\Ragdoll.dtp", *mirror = "cdc\\dtp\\animnodes\\Mirror.dtp",
               *overlay = "cdc\\dtp\\animnodes\\OverlayPose.dtp", *hosted = "dtp\\animnodes\\AutoHosted.dtp", *ragdollData = "dtp\\animnodes\\DX3RagdollData.dtp";
    Clip a(FIRST, 10, 10), b(FIRST + 1, 10, 20), c(FIRST + 2, 1, 5, true);
    States parts; // only for its fragments
    auto& first = parts.play(0);
    auto& second = parts.play(1);
    auto run = [&](Pipeline& pipe, const std::function<void(Runner&)>& check) {
        States g;
        g.add(PIPE, &pipe.graph);
        g.finish();
        Runner r(&g.graph);
        check(r);
        r.step(1);
    };
    auto gives = [&](Pipeline&& pipe, float x) { run(pipe, [=](Runner& r) { CHECK(near(r.x(), x) && r.run.HasPose() == (x != BIND)); }); };
    // What nodes do that are not known: nothing. The pose of a ragdoll is its second input
    gives(Pipeline({node(ANIM, fragment, &first), node(ANIM, mirror)}, {{0, 0, 1, 0}, {1, 0, OUT, 0}}), 10);
    // Mirror and OverlayPose are off if the game does not set their control, input 1 and 3. Then the
    // second pose of an overlay does not show
    gives(Pipeline({node(ANIM, fragment, &first), node(ANIM, mirror)}, {{0, 0, 1, 0}, {OUT, 0, 1, 1}, {1, 0, OUT, 0}}), 10);
    gives(Pipeline({node(ANIM, fragment, &first), node(ANIM, fragment, &second), node(ANIM, overlay)},
                   {{0, 0, 2, 0}, {1, 0, 2, 1}, {OUT, 1, 2, 2}, {OUT, 0, 2, 3}, {2, 0, OUT, 0}}), 10);
    gives(Pipeline({node(ANIM, fragment, &second), node(ANIM, ragdoll), node(ANIM, ragdollData)}, {{2, 0, 1, 0}, {0, 0, 1, 1}, {1, 0, OUT, 0}}), 20);
    gives(Pipeline({node(ANIM, ragdollData)}, {{0, 0, OUT, 0}}), BIND);
    gives(Pipeline({}, {}), BIND);
    // The wires of a graph inside another lead out of it
    Pipeline through({}, {{OUT, 1, OUT, 0}});
    gives(Pipeline({node(ANIM, fragment, &first), node(ANIM, fragment, &second), node(INNER, reinterpret_cast<char*>(&through.graph))},
                   {{0, 0, 2, 0}, {1, 0, 2, 1}, {2, 0, OUT, 0}}), 20);
    States inner;
    inner.add(PIPE, &through.graph);
    inner.finish();
    gives(Pipeline({node(ANIM, fragment, &first), node(STATE, reinterpret_cast<char*>(&inner.graph))}, {{0, 0, 1, 1}, {1, 0, OUT, 0}}), 10);
    // One node behind two wires goes on once in each step
    {
        Pipeline shared({node(ANIM, fragment, &first), node(STATE, nullptr)}, {{0, 0, 1, 0}, {1, 0, OUT, 0}});
        Pipeline direct({}, {{OUT, 0, OUT, 0}});
        States two;
        two.add(PIPE, &direct.graph), two.add(PIPE, &direct.graph);
        two.edge(0, 1, 1, 5, 5).freezeOld = 0;
        shared.nodes[1].data = two.finish();
        run(shared, [](Runner& r) {
            CHECK(r.run.Trigger(1));
            r.step(2);
            CHECK(near(r.elapsed(), 2));
        });
    }
    for (int steps : {3, 5}) for (bool own : {true, false}) { // the same for a graph
        States two, late, wraps;
        late.play(0), late.play(1);
        late.edge(0, 1, 0), late.when(0, {{condition(0, 3, 4)}});
        Pipeline direct({}, {{OUT, 0, OUT, 0}});
        wraps.add(PIPE, &direct.graph);
        two.add(PIPE, &direct.graph), own ? two.add(GRAPH, wraps.finish()) : two.add(PIPE, &direct.graph);
        two.edge(0, 1, 1, 20, 20).freezeOld = 0;
        Pipeline shared({node(STATE, reinterpret_cast<char*>(late.finish())), node(STATE, reinterpret_cast<char*>(two.finish()))},
                        {{0, 0, 1, 0}, {1, 0, OUT, 0}});
        run(shared, [=](Runner& r) {
            CHECK(r.run.Trigger(1));
            for (int i = 0; i < steps; ++i) r.step(1);
            // Without a graph of its own the second state is the same node, which starts again
            CHECK(near(r.x(), steps == 3 ? 10 : own ? 20 : 12.5f));
        });
    }
    // Damaged: wires to nowhere and in circles, graphs in themselves, settings that do not exist
    gives(Pipeline({node(ANIM, mirror)}, {{7, 0, OUT, 0}}), BIND);
    gives(Pipeline({node(ANIM, mirror)}, {{OUT, 3, OUT, 0}}), BIND);
    gives(Pipeline({node(ANIM, nullptr)}, {{0, 0, OUT, 0}}), BIND);
    gives(Pipeline({node(ANIM, fragment)}, {{0, 0, OUT, 0}}), BIND);
    gives(Pipeline({node(ANIM, hosted)}, {{0, 0, OUT, 0}}), BIND);
    gives(Pipeline({node(ANIM, mirror), node(ANIM, mirror)}, {{0, 0, 1, 0}, {1, 0, 0, 0}, {1, 0, OUT, 0}}), BIND);
    Pipeline endless({node(INNER, nullptr)}, {{0, 0, OUT, 0}});
    endless.nodes[0].data = &endless.graph;
    run(endless, [](Runner& r) { CHECK(!r.run.HasPose()); });
    {
        States g;
        g.add(GRAPH), g.play(0), g.edge(0, 1, 1);
        g.states[0].data = g.finish();
        Runner r(&g.graph);
        CHECK(!r.run.HasPose() && r.run.Trigger(1) && near(r.x(), 10));
    }
    {
        States g;
        g.add(PIPE, nullptr);
        Pipeline self({node(STATE, reinterpret_cast<char*>(&g.graph))}, {{0, 0, OUT, 0}});
        g.states[0].data = &self.graph;
        Runner r(g.finish());
        CHECK(!r.run.HasPose());
        r.step(1);
    }
    { // a chain of nodes that is too long
        std::vector<AnimGraphNode::Node> nodes(5000, node(ANIM, mirror));
        std::vector<AnimGraphNode::Edge> edges {{4999, 0, OUT, 0}};
        for (uint32_t i = 1; i < 5000; ++i) edges.push_back({i - 1, 0, i, 0});
        gives(Pipeline(nodes, edges), BIND);
    }
#ifdef ICARUS_NATIVE_RESOURCES
    { // the settings end before the offset
        auto far = first;
        far.extIndex = 0x7FFFFFF0;
        gives(Pipeline({node(ANIM, fragment, &far)}, {{0, 0, OUT, 0}}), BIND);
        far.extIndex = 30;
        gives(Pipeline({node(ANIM, fragment, &far)}, {{0, 0, OUT, 0}}), BIND);
    }
#endif
    { // start states and roots that do not exist
        States g;
        g.play(0);
        World w(g.finish(1));
        Host host;
        AnimComponentV2 component(w.instance);
        component.model = &w.model;
        AnimGraphRun none(component, w.data, host);
        CHECK(!none.root && !none.Trigger(1) && !none.HasPose());
        none.Update(1, 1);
        w.ref.graph = nullptr;
        CHECK(!AnimGraphRun(component, w.data, host).root);
        w.data.hasAnimGraph = 0;
        CHECK(!AnimGraphRun(component, w.data, host).root);
    }

    { // The game chooses, at each start of a dynamic fragment
        auto asks = first;
        asks.extIndex = ~0u, asks.dynamicSlot = 0xB;
        States g;
        g.add(FRAGMENT, &first), g.transient();
        Pipeline pipe({node(ANIM, dynamic, &asks)}, {{0, 0, OUT, 0}});
        g.add(PIPE, &pipe.graph);
        g.edge(0, 1, 1), g.edge(2, 1, 1), g.edge(1, 2, 0), g.edge(2, 0, 2);
        Runner r(g.finish());
        CHECK(r.run.Trigger(1) && r.state() == 2 && !r.run.HasPose());
        r.host.answers = true, r.host.answer = {1, 0, 0};
        r.step(1);
        CHECK(!r.run.HasPose() && r.run.Trigger(1) && near(r.x(), 20)); // from the next start on
        r.step(12);
        CHECK(near(r.elapsed(), 10)); // once, whatever the node says
        r.host.answer = {0, 0, -1};
        r.run.Trigger(1);
        r.step(12);
        CHECK(near(r.x(), 10) && near(r.elapsed(), 2));
        for (AnimAnswer bad : {AnimAnswer {8, 0}, AnimAnswer {-1, 0}, AnimAnswer {0, 1}, AnimAnswer {5, 0}}) {
            r.host.answer = bad;
            CHECK(r.run.Trigger(1) && !r.run.HasPose() && near(r.x(), BIND));
        }
        // Or it holds the pose that the instance has
        asks.dynamicMode = 1;
        AnimPoseNode shown(&r.component, false);
        r.component.poseNode = &shown;
        CHECK(r.run.Trigger(1) && !r.run.HasPose()); // none yet
        r.run.Trigger(2);
        shown.pose.AllocSegs(2, r.instance, 1), shown.pose.ClearSegValues(1);
        shown.pose.buffer->segments[1].trans.x = 77;
        CHECK(r.run.Trigger(1) && r.run.HasPose() && near(r.x(), 77));
        r.component.poseNode = nullptr;
    }
    { // A character stands: movement on its pose, or either of them alone
        Pipeline pipe({node(ANIM, "dtp\\animnodes\\SmartMovement.dtp")}, {{0, 0, OUT, 0}});
        States g;
        g.add(PIPE, &pipe.graph);
        auto stands = [&](AnimGraphChoice choice, float x) {
            Runner r(g.finish());
            CHECK(!r.run.HasPose());
            World w(&g.graph);
            Host host;
            host.standing = choice;
            AnimComponentV2 component(w.instance);
            component.model = &w.model;
            AnimGraphRun run(component, w.data, host);
            run.character = true;
            run.Start();
            AnimPose pose;
            run.Capture(*run.root, pose);
            CHECK(run.HasPose() == (x != BIND) && (x == BIND || near(pose.buffer->segments[1].trans.x, x)));
        };
        stands({2, 0, 1, 0, 0}, 15);
        stands({1, 0, 1, 0, 0}, 20); // a complete animation needs no pose
        stands({0, 0, 1}, 10);
        stands({5, 0, 1, 0, 0}, 10);
        stands({2, 0, 1}, BIND); // movement alone would fold it up
        stands({2, 0, 1, 5, 0}, BIND);
    }
}

// Standing, walking and the change between them
static void walks() {
    Clip stand(FIRST, 10, 10), walk(FIRST + 1, 10, 20), root(FIRST + 2, 10, 70);
    root.bones[0] = 21;
    Pipeline pipe({node(AnimGraphNode::NodeTypeEnum_AnimNode, "dtp\\animnodes\\SmartMovement.dtp")}, {{0, 0, OUT, 0}});
    States g;
    g.add(PIPE, &pipe.graph), g.play(3);
    g.edge(0, 1, 1), g.edge(1, 0, 2);
    struct Walker : Host {
        bool walks = false;
        AnimAnswer walk {1, 0, 1};
        bool Walking(AnimAnswer& out) override { out = walk; return walks; }
    } host;
    World w(g.finish());
    dtp::BoneMapEntry entries[] {{20, 1}, {21, 0}};
    w.bones.count = 2, w.bones.entries = entries;
    host.standing = {0, 0, 1};
    AnimComponentV2 component(w.instance);
    component.model = &w.model;
    AnimGraphRun run(component, w.data, host);
    run.character = true;
    run.Start();
    AnimPose pose;
    auto x = [&](int bone = 1) { run.Capture(*run.root, pose); return pose.buffer->segments[bone].trans.x; };
    CHECK(run.movementStep != run.step);
    run.Update(1, 1);
    CHECK(run.movementStep == run.step && near(x(), 10));
    host.walks = true;
    float last = 10;
    for (int i = 0; i < 9; ++i) {
        run.Update(1, 1);
        const float now = x();
        CHECK(now > last - 1e-4f && now <= 20.0001f);
        if (i == 2) CHECK(near(now, 14)); // 3 of 7.5 frames
        last = now;
    }
    CHECK(near(last, 20));
    for (int i = 0; i < 25; ++i) run.Update(1, 1); // it repeats
    CHECK(near(x(), 20));
    host.walks = false;
    run.Update(3, 1);
    CHECK(near(x(), 16));
    run.Update(6, 1);
    CHECK(near(x(), 10));
    host.walk = {2, 0, 1}, host.walks = true; // the root bone stays, the game moves the person
    run.Update(9, 1);
    CHECK(near(x(0), 0) && near(x(), BIND));
    root.free();
    run.Update(1, 1);
    CHECK(near(x(), 10)); // stands without the animation
    CHECK(run.Trigger(1));
    run.Update(1, 1);
    CHECK(run.movementStep != run.step); // another state does not walk
    CHECK(run.Trigger(2));
    run.Update(1, 1);
    CHECK(run.movementStep == run.step);
}

// Hiding behind low cover, with the library of another object
static void crouches() {
    Clip stand(FIRST, 10, 10), walk(FIRST + 1, 10, 20), down(FIRST + 20, 10, 60), low(FIRST + 21, 10, 110), other(FIRST + 22, 10, 210);
    Pipeline pipe({node(AnimGraphNode::NodeTypeEnum_AnimNode, "dtp\\animnodes\\SmartMovement.dtp")}, {{0, 0, OUT, 0}});
    States g;
    g.add(PIPE, &pipe.graph), g.play(3);
    g.edge(0, 1, 1), g.edge(1, 0, 2);
    std::vector<dtp::AnimEntry> list(39), few(38);
    list[37].animID = FIRST + 20, list[38].animID = FIRST + 21;
    dtp::AnimLibrary library {}, small {};
    library.animations = list.data(), library.count = 39;
    small.animations = few.data(), small.count = 38;
    const auto with = [](dtp::ObjectBaseData& data, const dtp::AnimLibrary& its) {
#ifdef ICARUS_NATIVE_RESOURCES
        data.animationLibrary = &its;
#else
        data.animationsC4 = reinterpret_cast<decltype(data.animationsC4)>(const_cast<dtp::AnimLibrary*>(&its));
#endif
    };
    dtp::ObjectBaseData data {}, smallData {};
    with(data, library), with(smallData, small);
    struct Person : Host {
        uint32_t weapon = 0;
        Object weapons[3] {}; // the last one has no library
        bool walks = false, isLoaded = true;
        uint32_t Crouching() override { return weapon; }
        const Object* Loaded(uint32_t object) override { return isLoaded && object >= 7 && object < 10 ? weapons + object - 7 : nullptr; }
        bool Walking(AnimAnswer& out) override { out = {1, 0, 1}; return walks; }
    } host;
    host.weapons[0].dtpData = &data, host.weapons[1].dtpData = &smallData;
    host.standing = {0, 0, 1};
    World w(g.finish());
    AnimComponentV2 component(w.instance);
    component.model = &w.model;
    AnimGraphRun run(component, w.data, host);
    run.character = true;
    run.Start();
    AnimPose pose;
    auto x = [&] { run.Capture(*run.root, pose); return pose.buffer->segments[1].trans.x; };
    run.Update(1, 1);
    CHECK(near(x(), 10) && run.crouched == 0);
    for (uint32_t bad : {1u, 8u, 9u}) { // not loaded, too short, without one
        host.weapon = bad;
        run.Update(5, 1);
        CHECK(near(x(), 10) && run.crouched == 0);
        host.weapon = 0;
        run.Update(1, 1);
    }
    host.weapon = 7;
    run.Update(1, 1);
    CHECK(run.crouched > 0 && run.crouched < 1 && x() > 10 && x() < 60);
    run.Update(4, 1);
    CHECK(run.crouched == 1 && near(x(), 60)); // on the way down
    CHECK(run.movementStep == run.step);
    for (int i = 0; i < 40; ++i) run.Update(1, 1);
    CHECK(run.crouched == 1 && near(x(), 110)); // stays there
    host.weapon = 0;
    run.Update(6, 1);
    CHECK(near(run.crouched, .5f) && near(x(), 60)); // half up, from the pose at the bottom
    run.Update(7, 1);
    CHECK(run.crouched == 0 && near(x(), 10));
    host.weapon = 7, host.walks = true;
    run.Update(5, 1);
    CHECK(run.crouched == 1 && near(x(), 60)); // from the start again
    host.weapon = 0;
    run.Update(13, 1);
    CHECK(run.crouched == 0 && near(x(), 20));
    host.weapon = 7;
    for (int i = 0; i < 20; ++i) run.Update(1, 1);
    CHECK(near(x(), 110));
    down.free(), low.free(); // the weapon is unloaded
    host.isLoaded = false;
    run.Update(1, 1);
    CHECK(run.crouched == 0 && near(x(), 20));
    CHECK(run.Trigger(1));
    run.Update(1, 1);
    CHECK(run.Trigger(2));
    run.Update(1, 1);
    CHECK(run.crouched == 0);
}

// How fast an animation of 1 s moves the root bone, for each kind of channel
static void speeds() {
    World w(nullptr);
    dtp::BoneMapEntry entry {21, 0};
    w.bones.entries = &entry;
    uint16_t bone = 21;
    auto speed = [&](uint16_t mask, std::vector<uint16_t> lengths, std::vector<float> values) {
        values.insert(values.begin(), 0);
        const uint16_t masks[] {0, mask};
        AnimFragment f {};
        f.mKeyCount = 4, f.mTimePerKey = 1000, f.mSegmentCount = 1;
        f.mBoneIDsDataPtr = &bone, f.mSegKeyListPtr = const_cast<uint16_t*>(masks), f.mLengthDataPtr = lengths.data(), f.mValueDataPtr = values.data();
        return AnimFragment_Speed(f, &w.model);
    };
    auto fixed = [](int16_t a, int16_t b) { float f; const int16_t v[] {a, b}; std::memcpy(&f, v, 4); return f; };
    CHECK(near(speed(0x20, {0, 0}, {-10, -110, -210, -310}), 300));
    CHECK(near(speed(0x30, {0, 0, 1}, {0, 10, 20, 30, 5}), 30)); // x moves, y is constant
    CHECK(near(speed(0x31, {1, 0, 0, 0, 0}, {.5f, 0, 1, 2, 3, 0, 1, 2, 4}), 5)); // after a rotation, in both directions
    CHECK(near(speed(0x20, {0, 1}, {fixed(0, 4096), fixed(8192, 12288)}), 3));
    CHECK(near(speed(0x20, {2, 0, 3, 2 | 1 << 8}, {0, -20, -10}), 30)); // over two keys and over one
    CHECK(near(speed(0x20, {2, 0, 2, 6}, {0, -60}), 30)); // the step is longer than the animation
    CHECK(near(speed(0x50, {1, 0, 0}, {5, 0, 1, 2, 3}), 0) && speed(0, {}, {}) == 0); // only up, nothing
    bone = 20; // not the root
    CHECK(speed(0x20, {0, 0}, {0, 100, 200, 300}) == 0);
}

// Random sets, and data that some kinds of objects have
static void games() {
    Clip a(FIRST, 10, 10), b(FIRST + 1, 10, 20), c(FIRST + 2, 10, 30);
    const uint16_t numbers[] {0, 1, 2};
    const dtp::AnimRandomEntry entries[] {{0, numbers, 1}, {0, numbers + 1, 0}, {0, numbers + 2, 3}, {0, nullptr, -1}};
    const dtp::AnimRandomSet sets[] {{4, entries}, {0, nullptr}, {1, entries + 1}, {1, entries + 2}};
    auto give = [&](World& w) {
        w.data.dwordD4 = 4;
#ifdef ICARUS_NATIVE_RESOURCES
        w.data.randomSets = sets;
#else
        w.data.dwordD8 = uint32_t(reinterpret_cast<uintptr_t>(sets));
#endif
    };
    {
        States g;
        g.play(3), g.edge(0, 0, 1);
        Runner r(g.finish());
        CHECK(!r.run.HasPose());
        give(r);
        r.settings[6] = 2; // a set
        int count[3] {};
        r.settings[7] = 0;
        for (int i = 0; i < 400; ++i) {
            CHECK(r.run.Trigger(1));
            ++count[int(r.x() / 10 + .5f) - 1];
        }
        CHECK(count[0] > 50 && count[0] < 150 && !count[1] && count[0] + count[2] == 400);
        for (uint16_t set : {1, 2, 3, 4, 9}) {
            r.settings[7] = set;
            CHECK(r.run.Trigger(1) && r.run.HasPose() == (set == 3));
        }
        r.settings[6] = 3; // an unknown kind of list
        CHECK(r.run.Trigger(1) && !r.run.HasPose());
        r.settings[6] = 1, r.settings[7] = 0; // the library, there is none
        CHECK(r.run.Trigger(1) && !r.run.HasPose());
    }

    // Family 0x5A: two states that take turns after times of their own
    dtp::AnimDelay delays[] {{0x30, 1, 1.f, 1.f}, {0x31, 1, 2.f, 2.5f}, {0x32, 0, 0, 0}};
    struct { uint16_t zero, family; uint32_t version; dtp::AnimDelays table; char gap[0x68 - 8 - sizeof(dtp::AnimDelays)]; dtp::AnimIdle idle; } tune {};
    tune.version = 0x3B00B, tune.table = {3, delays}, tune.idle = {0, numbers + 2};
    auto of = [&](World& w, uint16_t family) {
        tune.family = family;
#ifdef ICARUS_NATIVE_RESOURCES
        w.data.animDelays = family == 0x5A ? &tune.table : nullptr;
        w.data.animIdle = family == 0x55 ? &tune.idle : nullptr;
#else
        static_assert(offsetof(decltype(tune), idle) == 0x68);
        w.data.TuneDataPtr = &tune;
#endif
    };
    {
        States g;
        g.play(0), g.play(1);
        for (uint32_t i = 0; i < 2; ++i) g.edge(i, 1 - i, 0).id = 0x30 + i, g.when(i, {{condition(0xC)}});
        World w(g.finish(), 0x5A);
        of(w, 0x5A);
        AnimComponentV2 component(w.instance);
        component.model = &w.model;
        AnimGraphGame game(component, w.data, 0x5A);
        std::vector<int> changes;
        std::map<int, bool> times;
        for (int i = 0, last = 0; i < 3000; ++i) {
            game.run.Update(1, 1);
            if (game.run.root->GetState() != last) last = game.run.root->GetState(), changes.push_back(i);
        }
        CHECK(changes.size() >= 40 && changes[0] >= 29 && changes[0] <= 32);
        for (size_t i = 1; i < changes.size(); ++i) {
            const int frames = changes[i] - changes[i - 1];
            CHECK(i % 2 ? frames >= 59 && frames <= 78 : frames >= 29 && frames <= 32);
            if (i % 2) times[frames] = true;
        }
        CHECK(times.size() > 5); // chosen again each time
        g.edges[0].id = 0x32; // switched off, and one that is not in the table
        for (uint32_t id : {0x32u, 0x77u}) {
            g.edges[0].id = id;
            AnimGraphGame stays(component, w.data, 0x5A);
            for (int i = 0; i < 100; ++i) stays.run.Update(1, 1);
            CHECK(stays.run.root->GetState() == 0);
        }
        AnimGraphGame other(component, w.data, 2); // other kinds do not answer
        for (int i = 0; i < 100; ++i) other.run.Update(1, 1);
        CHECK(other.run.root->GetState() == 0);
    }
    {
        World w(nullptr, 0x55);
        AnimComponentV2 component(w.instance);
        AnimAnswer answer;
        CHECK(!AnimGraphGame(component, w.data, 0x55).Animation(0xC, answer));
        of(w, 0x55);
        CHECK(AnimGraphGame(component, w.data, 0x55).Animation(0xC, answer) && answer.animation == 2 && !answer.list && answer.loop == -1);
        CHECK(!AnimGraphGame(component, w.data, 0x55).Animation(0xB, answer));
        AnimGraphGame person(component, w.data, 0x53);
        CHECK(!person.Animation(5, answer));
        person.standing = {4, 1, 1, 3, 0};
        CHECK(person.Animation(5, answer) && answer.animation == 3 && !answer.list);
        CHECK(person.Animation(0xA, answer) && answer.animation == 4 && answer.list == 1 && !person.Animation(0xE, answer));
        dtp::TransitionCondition asked = condition(0xB);
        for (int value : {-1, 0, 1}) {
            actorAnswer = value;
            CHECK(person.Condition({}, asked, 0) == value);
        }
        CHECK(person.Condition({}, condition(5), 0) == 0);
    }
}

// Animations can go at any time
static void unloading() {
    Clip a(FIRST, 10, 10), b(FIRST + 1, 10, 20);
    States g;
    g.play(0), g.play(1);
    g.edge(0, 1, 1, 10, 10).freezeOld = 0;
    g.edge(1, 0, 1, 10, 10), g.edge(0, 0, 2);
    Runner r(g.finish());
    r.step(5);
    CHECK(near(r.x(), 10));
    a.free();
    CHECK(!r.run.HasPose() && near(r.x(), BIND));
    r.step(5);
    CHECK(r.elapsed() == FLT_MAX / 100);
    Clip again(FIRST, 10, 12); // loaded again, probably to the same place
    CHECK(!r.run.HasPose()); // not before the state starts again
    CHECK(r.run.Trigger(2) && near(r.x(), 12));
    r.step(2);
    CHECK(r.run.Trigger(1));
    r.step(5);
    CHECK(near(r.x(), 16));
    b.free(); // during a blend
    r.step(1);
    CHECK(!r.run.HasPose());
    r.x();
    r.step(20);
    CHECK(near(r.x(), BIND) && r.run.Trigger(1) && near(r.x(), 12));
    // Another animation takes the place of a freed one
    again.free();
    Clip other(FIRST + 7, 10, 99);
    CHECK(!r.run.HasPose() && near(r.x(), BIND));
}

// People who look at something
static void looks() {
    using Gains = dtp::LookAtGains;
    const Gains gains {5, .2f, .01f};
    // A head that turns by up to 1.2 to the sides and .6 up and down
    struct Head {
        LookAtAngles a;
        void look(const Vector& target, const Gains& gains, int frames) {
            for (int i = 0; i < frames; ++i) {
                const float yaw = -a.yaw.value * 1.2f, pitch = -a.pitch.value * .6f;
                const float x = target.x * std::cos(yaw) + target.y * std::sin(yaw), y = target.y * std::cos(yaw) - target.x * std::sin(yaw);
                Vector seen {x, y * std::cos(pitch) + target.z * std::sin(pitch), target.z * std::cos(pitch) - y * std::sin(pitch), 0};
                a.Update(&seen, gains, gains, .1f, .1f, 1 / 30.f);
                CHECK(std::fabs(a.yaw.value) <= 1 && std::fabs(a.pitch.value) <= 1);
            }
        }
    };
    {
        Head head;
        head.look({-500, 1000, 200, 0}, gains, 1);
        CHECK(head.a.yaw.value < 0 && head.a.yaw.value > -.3f); // not at once
        head.look({-500, 1000, 200, 0}, gains, 300);
        CHECK(std::fabs(head.a.yaw.value * -1.2f - std::atan2(500.f, 1000.f)) < .02f);
        CHECK(std::fabs(head.a.pitch.value * -.6f - std::atan2(200.f, std::sqrt(1.25e6f))) < .02f);
        head.look({500, 1000, 0, 0}, gains, 300);
        CHECK(std::fabs(head.a.yaw.value * 1.2f - std::atan2(500.f, 1000.f)) < .02f && std::fabs(head.a.pitch.value) < .04f);
        const float before = head.a.yaw.value;
        head.a.Update(nullptr, gains, gains, .1f, .1f, 1); // a tenth is left after a second
        CHECK(near(head.a.yaw.value, before * .1f));
        head.a.Update(nullptr, gains, gains, 1, 1, 1);
        CHECK(near(head.a.yaw.value, before * .1f));
        head.a.Update(nullptr, gains, gains, 0, 0, 0);
        const LookAtAngles still = head.a;
        const Vector close {30, 20, 10, 0};
        head.a.Update(&close, gains, gains, .1f, .1f, .1f);
        CHECK(near(head.a.yaw.value, still.yaw.value) && near(head.a.pitch.value, still.pitch.value));
    }
    for (float side : {-1.f, 1.f}) { // behind: as far as it can turn, and it does not change the side
        Head head;
        head.look({side * 800, -200, 600, 0}, gains, 200);
        CHECK(head.a.yaw.value == side);
        head.look({side * -100, -1000, 600, 0}, gains, 200);
        CHECK(head.a.yaw.value == side);
    }
    {
        LookAtAngles a;
        const Vector ahead {-500, 1000, 0, 0};
        a.Update(&ahead, gains, gains, .1f, .1f, 0); // paused
        a.Update(&ahead, {}, {}, .1f, .1f, 1);
        CHECK(a.yaw.value == 0);
        a.Update(&ahead, {1e9f, 0, 0}, {}, .1f, .1f, .01f); // there is a highest speed
        CHECK(near(a.yaw.value, -.08f));
    }
    {
        LookAtAngles a;
        float w[9];
        a.GetWeights(w);
        for (int i = 0; i < 9; ++i) CHECK(w[i] == (i == 4));
        a.yaw.value = -.25f, a.pitch.value = .5f;
        a.GetWeights(w);
        const float expected[9] {0, 0, 0, .125f, .375f, 0, .125f, .375f, 0};
        for (int i = 0; i < 9; ++i) CHECK(near(w[i], expected[i]));
        a.yaw.value = 1, a.pitch.value = -1;
        a.GetWeights(w);
        for (int i = 0; i < 9; ++i) CHECK(w[i] == (i == 2));
    }

    // The choice to look
    static uint32_t rolled, rolls;
    auto roll = +[]() -> uint32_t { ++rolls; return rolled; };
    const char* name = "near";
    dtp::LookAtRule rules[2] {{name, 1, 1, 0, 0, 1, -1, 100, 0}, {name, 1, 1, 0, 0, 1, 2, 50, 0}};
    GlobalDatabase database {};
    database.lookAtRules = rules, database.numLookAtRules = 2, database.lookAtPlayerNear = 0;
    dtp::NpcSettings settings {};
    settings.chanceNear = 20, settings.nearDistance = 100;
    {
        LookAtPlayer person;
        auto update = [&](float distance, bool sees = true) { return person.Update(database, settings, distance, sees, 1, roll); };
        rolls = 0, rolled = 20;
        CHECK(!update(101) && !update(50, false) && !rolls);
        CHECK(update(100) == rules && rolls == 2 && update(50) == rules && update(99) == rules && rolls == 2);
        CHECK(!update(50, false) && update(50) == rules && !update(INFINITY));
        rolled = 21, rolls = 0; // once each time
        CHECK(!update(50) && !update(50) && rolls == 1);
        rolled = 1;
        CHECK(!update(50) && !update(200) && update(50));
        settings.chanceNear = 0;
        CHECK(!update(50) && !update(200) && !update(50));
        settings.chanceNear = 100;
        CHECK(update(50) && !update(200));
        database.lookAtPlayerNear = 1, rolled = 51; // the rule has a chance as well, and it ends
        CHECK(!update(50) && !update(200));
        rolled = 50;
        CHECK(update(50) == rules + 1 && update(50) && update(50) && !update(50) && !update(50));
        database.lookAtPlayerNear = 2; // there is none
        CHECK(!update(200) && !update(50));
        database.lookAtRules = nullptr, database.lookAtPlayerNear = 0;
        CHECK(!update(200) && !update(50));
    }
    const Gains usual[3] {{1, 0, 0}, {2, 0, 0}, {3, 0, 0}};
    const dtp::LookAtTuning tunings[2] {{7, {{4, 0, 0}, {5, 0, 0}, {6, 0, 0}}}, {0, {{7, 0, 0}, {8, 0, 0}, {9, 0, 0}}}};
    const Vector point {700, -700, 0, 0}; // to the right in front of a bone, which looks along -y
    {
        AnimLook look = AnimLook::Make(rules[0], point, usual, tunings, 2);
        CHECK(look.parts[0] && look.parts[1] && !look.parts[2] && look.target.x == 700);
        CHECK(look.gains[0].p == 1 && look.gains[1].p == 8 && look.gains[2].p == 9);
        rules[0].part1 = dtp::LookAtRule::Pass, rules[0].tuning = 7;
        look = AnimLook::Make(rules[0], point, usual, tunings, 2);
        CHECK(!look.parts[1] && look.gains[1].p == 5 && look.gains[2].p == 3);
        look = AnimLook::Make(rules[0], point, usual, nullptr, 0);
        CHECK(look.gains[1].p == 2);
    }

    // In a graph
    Clip pose(FIRST, 1, 10), left(FIRST + 2, 1, -4, true), right(FIRST + 3, 1, 4, true);
    constexpr auto ANIM = AnimGraphNode::NodeTypeEnum_AnimNode, INNER = AnimGraphNode::NodeTypeEnum_EmbeddedPipe;
    States parts; // only for its fragment
    struct { float yaw, pitch; uint32_t bone, animations; } data {.1f, .1f, 32, 36};
    using Binding = AnimGraphNode::Binding;
    std::vector<Binding> bindings {{Binding::Bool, 0x25}, {Binding::Vector, 0x28}, {Binding::Vector, 0x2C}, {Binding::Vector, 0x2D},
                                   {Binding::None}, {Binding::Bones, 0, {0xFFFF}}, {Binding::Number, 0}};
    Pipeline pipe({node(ANIM, "cdc\\dtp\\animnodes\\Fragment.dtp", &parts.play(0)), node(ANIM, "dtp\\animnodes\\AdditiveLookAt.dtp", &data)},
                  {{0, 0, 1, 0}, {OUT, 5, 1, 1}, {OUT, 0, 1, 2}, {OUT, 1, 1, 3}, {OUT, 2, 1, 4}, {OUT, 3, 1, 5}, {1, 0, OUT, 0}});
    pipe.graph.bindings = bindings.data(), pipe.graph.numInputs = uint32_t(bindings.size());
    Pipeline outer({node(INNER, reinterpret_cast<char*>(&pipe.graph))}, {{0, 0, OUT, 0}}); // wires nothing to it
    Matrix matrices[2] {identity4x4, identity4x4};
    const BoneSet half[] {{.5f, 0, 249}};
    const BoneSet* sets[BoneSets::count] {half};
    auto run = [&](const std::function<void(Runner&)>& check) {
        for (Pipeline* p : {&pipe, &outer}) {
            States g;
            g.add(PIPE, &p->graph);
            g.finish();
            Runner r(&g.graph);
            r.component.matrices = matrices;
            check(r);
        }
    };
    auto enable = [&](Runner& r, bool on, const Vector& target) {
        r.run.SetVariable(0x25, on);
        r.run.SetVector(0x28, target);
        for (uint32_t gains : {0x2C, 0x2D}) r.run.SetVector(gains, {15, .1f, .01f, 0});
    };
    auto step = [](Runner& r, int frames) { float x = 0; for (int i = 0; i < frames; ++i) r.step(1), x = r.x(); return x; };
    run([&](Runner& r) {
        CHECK(r.run.HasPose() && near(step(r, 3), 10));
        enable(r, true, point);
        const float first = step(r, 1);
        CHECK(near(first, 10 - 4 * 8 / 30.f)); // at the highest speed
        CHECK(near(r.x(), first)); // asking again changes nothing
        CHECK(near(step(r, 60), 6)); // the bone does not turn here, so it goes as far as it can
        enable(r, true, {-700, -700, 0, 0});
        CHECK(near(step(r, 120), 14));
        enable(r, false, point);
        const float back = step(r, 15);
        CHECK(back < 13 && back > 10 && std::fabs(step(r, 200) - 10) < 1e-3f);
        enable(r, true, {NAN, 0, 0, 0});
        CHECK(std::fabs(step(r, 30) - 10) < 1e-3f);
        enable(r, true, point);
        r.component.matrices = nullptr;
        CHECK(std::fabs(step(r, 30) - 10) < 1e-3f);
        r.component.matrices = matrices;
        CHECK(near(step(r, 60), 6));
        left.free(); // animations can go at any time
        left.handle = NONE;
        CHECK(near(step(r, 1), 10));
        new (&left) Clip(FIRST + 2, 1, -4, true);
    });
    // Without what it needs, the pose stays as it is
    auto nothing = [&] { run([&](Runner& r) { enable(r, true, point); CHECK(near(step(r, 30), 10)); }); };
    for (uint32_t i : {0, 1}) {
        const Binding was = std::exchange(bindings[i], {Binding::None});
        nothing();
        bindings[i] = {Binding::Number, was.value};
        nothing();
        bindings[i] = was;
    }
    pipe.edges.push_back({OUT, 6, 1, 6}), pipe.graph.edges = pipe.edges.data(), ++pipe.graph.numEdges; // a forced angle
    nothing();
    --pipe.graph.numEdges;
    pipe.graph.numInputs = 0;
    nothing();
    pipe.graph.numInputs = uint32_t(bindings.size());
    pipe.nodes[1].namedNodeData = nullptr;
    nothing();
    pipe.nodes[1].namedNodeData = &data;
    bindings[5].value = 1; // a set in a variable
    nothing();
    bindings[5].value = 0;
    bindings[0].value = 0; // never enabled
    nothing();
    bindings[0].value = 0x25;
#ifdef ICARUS_NATIVE_RESOURCES
    data.animations = 40; // its end is outside of the settings
    nothing();
    data.animations = 36, data.bone = 0xFFFFFFFE;
    nothing();
    data.bone = 32;
#endif
    // Half of it for a bone set of the object. The nodes are made at the start, so it has to be there before
    {
        bindings[5].constant[0] = 0;
        States g;
        g.add(PIPE, &pipe.graph);
        g.finish();
        World w(&g.graph);
        w.object.boneSets = sets;
        Host host;
        AnimComponentV2 component(w.instance);
        component.model = &w.model, component.matrices = matrices;
        AnimGraphRun run(component, w.data, host);
        run.SetVariable(0x25, 1), run.SetVector(0x28, point);
        for (uint32_t gains : {0x2C, 0x2D}) run.SetVector(gains, {15, .1f, .01f, 0});
        AnimPose result;
        for (int i = 0; i < 60; ++i) run.Update(1, 1), run.Capture(*run.root, result);
        CHECK(near(result.buffer->segments[1].trans.x, 8));
    }
    { // through the component
        bindings[5].constant[0] = 7; // the object has no sets, so that is all bones
        States g;
        g.add(PIPE, &pipe.graph);
        g.finish();
        World w(&g.graph, 0x53);
        AnimComponentV2 person(w.instance);
        person.SetLook({}); // no graph yet
        person.Init(&w.model);
        Matrix buffer[3] {identity4x4, identity4x4, identity4x4};
        person.matrices = buffer + 1;
        auto x = [&](int frames) { for (int i = 0; i < frames; ++i) person.Update(1), person.BuildTransforms(); return buffer[2].m[3][0]; };
        CHECK(near(x(2), 10));
        AnimLook look;
        look.parts[0] = true, look.target = point, look.gains[0] = {15, .1f, .01f};
        person.SetLook(look);
        CHECK(near(x(60), 6));
        person.SetLook({});
        CHECK(std::fabs(x(200) - 10) < 1e-3f);
    }
}

// A face that speaks, on top of what the body does
static void faces() {
    using Binding = AnimGraphNode::Binding;
    constexpr auto ANIM = AnimGraphNode::NodeTypeEnum_AnimNode;
    const auto actorBytes = FaceBytes::actor(), speechBytes = FaceBytes::speech();
    CharacterData character;
    CHECK(character.face.Parse(actorBytes.data(), actorBytes.size()));
    character.face.firstSegment = 1;
    auto speech = std::make_shared<FaceAnimation>();
    CHECK(speech->Parse(speechBytes.data(), speechBytes.size()));
    Clip body(FIRST, 1, 10);
    States parts;
    float fade = 10; // frames
    std::vector<Binding> bindings {{Binding::Number, 0, {0x3F800000}}, {Binding::Bones, 0, {1}}};
    Pipeline pipe({node(ANIM, "cdc\\dtp\\animnodes\\Fragment.dtp", &parts.play(0)), node(ANIM, "cdc\\dtp\\animnodes\\FaceFxNode.dtp", &fade)},
                  {{0, 0, 1, 0}, {OUT, 0, 1, 1}, {OUT, 1, 1, 2}, {1, 0, OUT, 0}});
    pipe.graph.bindings = bindings.data(), pipe.graph.numInputs = uint32_t(bindings.size());
    States g;
    g.add(PIPE, &pipe.graph);
    g.finish();
    const BoneSet none[] {{1, 0, 0}, {0, 0, -1}}, whole[] {{1, 0, 249}};
    const BoneSet* sets[BoneSets::count] {none, whole};
    constexpr float unit = 3.160599947f;
    struct Clock : FaceClock { float time = 0; bool GetTime(float& t) override { t = time; return true; } };

    auto run = [&](const std::function<void(AnimComponentV2&, const std::function<float(float)>&, World&)>& check) {
        World w(&g.graph, 0x53);
        w.object.character = &character, w.object.boneSets = sets;
        AnimComponentV2 person(w.instance);
        person.Init(&w.model);
        Matrix buffer[3] {identity4x4, identity4x4, identity4x4};
        person.matrices = buffer + 1;
        check(person, [&](float frames) { person.Update(frames), person.BuildTransforms(); return buffer[2].m[3][0]; }, w);
    };
    run([&](AnimComponentV2& person, const std::function<float(float)>& x, World&) {
        CHECK(near(x(1), 10) && !person.GetFace());
        person.StopSpeaking();
        auto clock = std::make_shared<Clock>();
        CHECK(person.Speak(speech, clock) && !person.Speak(speech, clock));
        const float shape = -10.5f * unit; // "open" is one half at the start of the sound
        CHECK(std::fabs(x(5) - (10 + shape) / 2) < .01f); // half of the fade
        CHECK(std::fabs(x(5) - shape) < .01f && std::fabs(x(0) - shape) < .01f && std::fabs(x(5) - shape) < .01f);
        clock->time = 1;
        CHECK(std::fabs(x(5) - (10 + shape) / 2) < .01f && !person.GetFace()->IsPlaying()); // the last shape fades out
        CHECK(near(x(5), 10) && near(x(1), 10));
        CHECK(person.Speak(speech, nullptr) && x(20) < 0);
        person.StopSpeaking();
        CHECK(near(x(20), 10));
    });
    auto nothing = [&](bool speaks = true) {
        run([&](AnimComponentV2& person, const std::function<float(float)>& x, World&) { CHECK(person.Speak(speech, nullptr) == speaks && near(x(5), 10) && near(x(10), 10)); });
    };
    bindings[1].constant[0] = 0; // a set without the bone
    nothing();
    bindings[1].constant[0] = 1, bindings[1].value = 1; // a set in a variable
    nothing();
    bindings[1].value = 0, bindings[0].type = Binding::Vector;
    nothing();
    bindings[0].type = Binding::Number, bindings[0].constant[0] = 0; // no weight
    nothing();
    bindings[0].constant[0] = 0x3F800000, fade = NAN;
    nothing();
    fade = 0; // at once
    run([&](AnimComponentV2& person, const std::function<float(float)>& x, World&) { CHECK(person.Speak(speech, nullptr) && x(1) < 0); });
    character.face.firstSegment = 2; // outside of the skeleton
    nothing();
    character.face.firstSegment = 1;
    run([&](AnimComponentV2& person, const std::function<float(float)>& x, World& w) {
        w.object.character = nullptr;
        CHECK(!person.Speak(speech, nullptr) && near(x(5), 10));
    });
}

// A face that speaks over finished matrices
static void lips() {
    FaceActor actor;
    actor.firstSegment = 2;
    actor.bones.resize(12);
    for (auto& bone : actor.bones) bone.weight = 1;
    Segment segments[17] {};
    segments[0].parent = ~0u;
    for (uint32_t i = 1; i < 14; ++i) segments[i].parent = i < 4 ? i - 1 : 3; // 3 is the head
    segments[14].parent = 11, segments[15].parent = 14, segments[16].parent = 1; // two on a bone of the lips, one on the body
    const float quarter = 1.5707963f;
    auto pose = [](Vector turn, float x, float y, float z) {
        Matrix m;
        const Quat q {turn};
        MathUtil::QuatLogToMatrix(&m, &q);
        m.m[3][0] = x, m.m[3][1] = y, m.m[3][2] = z, m.m[3][3] = 1;
        return m;
    };
    const Vector none {}, z {0, 0, quarter, 0}, x {quarter, 0, 0, 0};
    std::vector<Matrix> rest(17);
    rest[0] = pose(z, 100, 0, 0);
    for (uint32_t i = 1; i < 17; ++i) rest[i] = rest[segments[i].parent] * pose(i == 3 ? x : none, float(i), 1, 0);
    std::vector<FaceBonePose> face(12);
    for (uint32_t i = 0; i < 12; ++i) face[i] = {z, {0, 0, 50.f + float(i), 0}};
    auto same = [](const Matrix& a, const Matrix& b) {
        for (int i = 0; i < 16; ++i) if (std::fabs(a.m[i / 4][i % 4] - b.m[i / 4][i % 4]) > 1e-3f) return false;
        return true;
    };
    auto check = [&](const BoneSet* bones, std::initializer_list<uint32_t> replaced, uint32_t count = 17) {
        auto m = rest;
        FaceActor_Replace(actor, face, bones, segments, count, m.data());
        auto want = rest;
        for (uint32_t i = 1; i < count; ++i) {
            const bool is = std::find(replaced.begin(), replaced.end(), i) != replaced.end();
            want[i] = want[segments[i].parent] * (is ? pose(z, 0, 0, 48.f + float(i)) : pose(i == 3 ? x : none, float(i), 1, 0));
        }
        for (uint32_t i = 0; i < 17; ++i) CHECK(same(m[i], want[i]));
    };
    const BoneSet two[] {{0, 0, 5}, {1, 6, 6}, {0, 7, 10}, {1, 11, 11}, {0, 12, 16}, {0, -1, -1}}, head[] {{0, 0, 2}, {1, 3, 3}, {0, 4, 16}, {0, -1, -1}};
    check(two, {6, 11});
    check(head, {3}); // everything on it comes along
    check(nullptr, {4, 11, 12, 13}); // the usual ones: 2 and from 9 on of the face
    check(nullptr, {4}, 5); // a short model
    check(two, {}, 1);
    check(two, {}, 0);
    face.resize(5); // and a short face
    check(two, {6});
    face.clear();
    check(nullptr, {});
    face.resize(12, {z, {0, 0, 50, 0}});
    actor.firstSegment = ~0u;
    check(nullptr, {});

    Object object {};
    const BoneSet* sets[BoneSets::count] {};
    CHECK(!FaceActor_Lips(object));
    object.boneSets = sets;
    CHECK(!FaceActor_Lips(object));
    sets[20] = two;
    CHECK(FaceActor_Lips(object) == two);
    sets[23] = head;
    CHECK(FaceActor_Lips(object) == head);
}

// The component of an instance: sections of uber objects, objects without a graph, and native 4
static void component() {
    Clip a(FIRST, 10, 10), b(FIRST + 1, 10, 20);
    States g;
    g.transient(), g.edge(1, 0, 54), g.edge(0, 1, 0), g.edge(1, 0, -3);
    dtp::FragmentNode asks {};
    asks.extIndex = ~0u, asks.m_loopMode = 0x101, asks.m_playspeed = 1, asks.dynamicSlot = 0xB;
    Pipeline pipe({node(AnimGraphNode::NodeTypeEnum_CustomNode, "dtp\\animnodes\\DynamicFragment.dtp", &asks)}, {{0, 0, OUT, 0}});
    g.add(PIPE, &pipe.graph);
    g.finish(1);
    Matrix matrices[3]; // the first is that of the instance
    auto x = [&](AnimComponentV2& c) {
        for (auto& m : matrices) m = identity4x4;
        c.matrices = matrices + 1;
        c.BuildTransforms();
        return matrices[2].m[3][0];
    };
    {
        World w(&g.graph, 2);
        AnimComponentV2 section(w.instance);
        CHECK(!ANIM_TriggerTransition(nullptr, 54) && !ANIM_TriggerTransition(w.instance, 54));
        w.instance->animComponentV2 = &section;
        CHECK(!ANIM_TriggerTransition(w.instance, 54));
        section.Init(&w.model);
        CHECK(section.HasGraph());
        section.SetSectionAnimation(1, 0);
        CHECK(near(x(section), 20) && section.graphOutput);
        CHECK(!ANIM_TriggerTransition(w.instance, 53) && ANIM_TriggerTransition(w.instance, 54) && ANIM_TriggerTransition(w.instance, 0x70000 | 54));
        CHECK(ANIM_TriggerTransition(w.instance, -3) && ANIM_TriggerTransition(w.instance, 0xFFFD) && !ANIM_TriggerTransition(w.instance, 3));
        section.SetSectionAnimation(0, 1);
        section.Update(1);
        CHECK(near(x(section), 20)); // until the trigger comes
        CHECK(section.TriggerStateTransition(54) && near(x(section), 10));
        section.Update(-1);
        section.PlayWithoutGraph(1);
        CHECK(!section.HasGraph() && near(x(section), 20) && !ANIM_TriggerTransition(w.instance, 54));
    }
    { // A button of one bone: all of the clip moves its root, and as far in the tenth frame as in the first
        World w(&g.graph, 2);
        AnimComponentV2 button(w.instance);
        button.Init(&w.model);
        const auto segments = w.model.oldNumSegments;
        w.model.oldNumSegments = 1;
        button.PlayWithoutGraph(1);
        for (auto& m : matrices) m = identity4x4;
        matrices[0].m[3][1] = 5;
        button.matrices = matrices + 1;
        for (int i = 0; i < 10; ++i) {
            button.BuildTransforms();
            CHECK(near(matrices[1].m[3][0], 20) && near(matrices[1].m[3][1], 5) && near(matrices[0].m[3][0], 0) && near(matrices[0].m[3][1], 5));
        }
        // A person's root moves in the pose, but not the place where they stand
        const uint32_t family = w.instance->objectFamilyId;
        w.instance->objectFamilyId = 0x53;
        for (int i = 0; i < 10; ++i) {
            button.BuildTransforms();
            CHECK(near(matrices[1].m[3][0], 20) && near(matrices[1].m[3][1], 5) && near(matrices[0].m[3][0], 0) && near(matrices[0].m[3][1], 5));
        }
        w.instance->objectFamilyId = family;
        // On a wall it is held by that bone, so it stays where it is, however it is turned
        button.heldSegment = 0;
        const Matrix wall {{{0, 1, 0, 0}, {-1, 0, 0, 0}, {0, 0, 1, 0}, {7, 5, 3, 1}}};
        for (const Matrix& place : {identity4x4, wall}) {
            matrices[0] = place;
            button.BuildTransforms();
            for (int r = 0; r < 4; ++r) for (int c = 0; c < 3; ++c)
                CHECK(near(matrices[1].m[r][c], place.m[r][c]) && near(matrices[0].m[r][c], place.m[r][c]));
        }
        button.heldSegment = 1; // the model has no such bone
        button.BuildTransforms();
        CHECK(near(matrices[1].m[3][1], 25));
        w.model.oldNumSegments = segments;
        // Held by the second bone: that one is where the model has it, and the first one gives way
        matrices[0] = identity4x4;
        button.heldSegment = -1;
        button.BuildTransforms();
        const float root = matrices[1].m[3][0], tip = matrices[2].m[3][0], built = w.model.GetSegmentList()[1].pivot.x;
        CHECK(!near(tip, built));
        button.heldSegment = 1;
        button.BuildTransforms();
        CHECK(near(matrices[2].m[3][0], built) && near(matrices[1].m[3][0], root - tip + built));
    }
    { // The player and objects without a graph repeat an animation
        World w(&g.graph, 3);
        AnimComponentV2 player(w.instance);
        player.Init(&w.model);
        CHECK(!player.HasGraph() && near(x(player), 10));
        w.instance->objectFamilyId = 2, w.data.hasAnimGraph = 0;
        AnimComponentV2 plain(w.instance);
        plain.Init(&w.model);
        plain.SetSectionAnimation(1, 1);
        CHECK(!plain.HasGraph() && near(x(plain), 20));
        plain.SetSectionAnimation(0xFFFF, 1), plain.SetSectionAnimation(8, 1);
        plain.Update(1);
        CHECK(near(x(plain), 20));
        w.object.numAnims = 0;
        AnimComponentV2 none(w.instance);
        none.Init(&w.model);
        none.Update(1);
        CHECK(!none.graphOutput && x(none) == 0);
    }
}

// What people do while nothing happens, over the way they stand
static void occupations() {
    Clip stand(FIRST, 10, 10), walk(FIRST + 1, 10, 50), a(FIRST + 20, 10, 20), b(FIRST + 21, 10, 30), c(FIRST + 22, 10, 40), still(FIRST + 23, 1, 60),
        moves(FIRST + 24, 10, 70, true);
    dtp::AnimEntry list[6] {};
    for (uint16_t i = 0; i < 6; ++i) list[i].animID = FIRST + 20 + i;
    Object clips {};
    clips.animations = list, clips.numAnims = 6;
    loadedObject = &clips;
    Pipeline pipe({node(AnimGraphNode::NodeTypeEnum_AnimNode, "dtp\\animnodes\\SmartMovement.dtp")}, {{0, 0, OUT, 0}});
    States g;
    g.add(PIPE, &pipe.graph), g.play(3);
    g.edge(0, 1, 1), g.edge(1, 0, 2);
    struct Person : Host {
        Occupation occupation;
        bool other = false, walks = false;
        Place place = Place::Arrived;
        Place AtPlace() override { return place; }
        bool has = true;
        std::shared_ptr<const Occupation> Occupied(bool& sex) override { sex = other; return {std::shared_ptr<void>(), has ? &occupation : nullptr}; }
        const Object* Loaded(uint32_t object) override { return OCCUPATION_Object(object); }
        bool Walking(AnimAnswer& out) override { out = {1, 0, 1}; return walks; }
        using Exit = Occupation::Exit;
        uint32_t state(uint32_t kind, uint16_t animation, std::vector<Exit> exits, uint16_t second = 0xFFFF) {
            occupation.states.push_back({kind, animation, second, uint32_t(occupation.exits.size()), uint32_t(exits.size())});
            occupation.exits.insert(occupation.exits.end(), exits.begin(), exits.end());
            return uint32_t(occupation.states.size() - 1);
        }
        Person() { occupation.object = 0x11E, occupation.end = 99, standing = {0, 0, 1}; }
    };
    struct Shown : World {
        AnimComponentV2 component;
        AnimGraphRun run;
        AnimPose pose;
        Shown(dtp::AnimStateGraph* graph, Person& host) : World(graph), component(instance), run((component.model = &model, component), data, host) {
            run.character = true;
            run.Start();
        }
        float x() { run.Capture(*run.root, pose); return pose.buffer->segments[1].trans.x; }
        void step(float frames) { run.Update(frames, 1); }
    };
    constexpr auto A = Occupation::Animation, T = Occupation::Through;
    { // one after the other, over a state without an animation, and with a blend
        Person p;
        p.state(T, 0, {{1, 1, 5}}), p.state(A, 0, {{2, 1, 0}}), p.state(T, 0, {{3, 1, 4}}), p.state(A, 1, {{1, 1, 0}});
        Shown s(g.finish(), p);
        CHECK(near(s.x(), 20));
        s.step(9);
        CHECK(near(s.x(), 20));
        s.step(1);
        CHECK(near(s.x(), 20)); // the blend begins
        s.step(1);
        CHECK(near(s.x(), 22.5f));
        s.step(3);
        CHECK(near(s.x(), 30));
        s.step(7); // over the end of this one, too
        CHECK(near(s.x(), 20));
        p.walks = true;
        for (int i = 0; i < 9; ++i) s.step(1);
        CHECK(near(s.x(), 50)); // who walks has no time for it
        p.walks = false;
        for (int i = 0; i < 9; ++i) s.step(1);
        CHECK(near(s.x(), 20) || near(s.x(), 30));
        CHECK(s.run.Trigger(1) && s.run.Trigger(2) && near(s.x(), 20)); // from the start again
    }
    { // by weight, never by a way without one or to the end
        Person p;
        p.occupation.end = 3;
        p.state(T, 0, {{1, 3, 0}, {2, 1, 0}, {3, 100, 0}, {4, 0, 0}, {4, -5, 0}}), p.state(A, 0, {{0, 1, 0}}), p.state(A, 1, {{0, 1, 0}});
        p.state(A, 2, {}), p.state(A, 2, {});
        Shown s(g.finish(), p);
        int count[2] {};
        for (int i = 0; i < 400; ++i) {
            const float x = s.x();
            CHECK(near(x, 20) || near(x, 30));
            ++count[near(x, 30)];
            s.step(10);
        }
        CHECK(count[0] > 240 && count[1] > 50);
    }
    for (bool other : {false, true}) { // two sexes, and what has no second animation
        Person p;
        p.other = other;
        p.state(A, 0, {{1, 1, 0}}, 2), p.state(A, 1, {{0, 1, 0}});
        Shown s(g.finish(), p);
        CHECK(near(s.x(), other ? 40 : 20));
        s.step(10);
        CHECK(near(s.x(), 30));
    }
    { // the usual way to stand if it leads nowhere
        const std::function<void(Person&)> ends[] {
            [](Person& p) { p.state(T, 0, {}); },
            [](Person& p) { p.state(T, 0, {{1, 1, 0}}), p.state(T, 0, {{0, 1, 0}}); }, // a circle
            [](Person& p) { p.state(A, 0xFFFF, {}); },
            [](Person& p) { p.state(Occupation::Interruption, 0, {{0, 1, 0}}); },
            [](Person& p) { p.state(T, 0, {{0, 1, 0}}), p.occupation.end = 0; },
        };
        for (auto& make : ends) {
            Person p;
            make(p);
            Shown s(g.finish(), p);
            for (int i = 0; i < 40; ++i) s.step(1);
            CHECK(near(s.x(), 10));
        }
        Person p; // after an animation
        p.state(A, 0, {});
        Shown s(g.finish(), p);
        CHECK(near(s.x(), 20));
        s.step(11);
        CHECK(near(s.x(), 10));
        s.step(100);
        CHECK(near(s.x(), 10));
    }
    { // who is there already did not arrive, and who is away does nothing
        Person p;
        p.state(A, 0, {{1, 1, 5}}), p.state(A, 1, {{1, 1, 0}});
        p.place = AnimGraphHost::Place::Away;
        Shown s(g.finish(), p);
        for (int i = 0; i < 40; ++i) { CHECK(near(s.x(), 10)); s.step(1); }
        p.place = AnimGraphHost::Place::There;
        s.step(1);
        CHECK(near(s.x(), 30)); // at once, without a blend
        s.step(11);
        CHECK(near(s.x(), 30));
        p.place = AnimGraphHost::Place::Away;
        s.step(1);
        CHECK(near(s.x(), 10));
        p.place = AnimGraphHost::Place::Arrived;
        s.step(1);
        CHECK(near(s.x(), 20));
        p.occupation.exits.clear(), p.occupation.states = {{A, 0, 0xFFFF, 0, 0}}; // it has nothing else
        p.place = AnimGraphHost::Place::There;
        Shown alone(g.finish(), p);
        for (int i = 0; i < 40; ++i) { CHECK(near(alone.x(), 10)); alone.step(1); }
    }
    { // it can begin and end at any time, with a blend
        Person p;
        p.has = false;
        p.state(A, 0, {{0, 1, 0}});
        Shown s(g.finish(), p);
        s.step(1);
        CHECK(near(s.x(), 10));
        p.has = true;
        float last = s.x();
        for (int i = 0; i < 20; ++i) { s.step(1); CHECK(s.x() >= last - 0.01f && s.x() <= last + 2); last = s.x(); }
        CHECK(near(last, 20));
        p.has = false;
        for (int i = 0; i < 20; ++i) { s.step(1); CHECK(s.x() <= last + 0.01f && s.x() >= last - 2); last = s.x(); }
        CHECK(near(last, 10));
        p.has = true, s.step(3), p.has = false, s.step(1), p.has = true, s.step(1); // in the middle of it
        for (int i = 0; i < 20; ++i) s.step(1);
        CHECK(near(s.x(), 20));
    }
    { // a single frame does not stop it
        Person p;
        p.state(A, 3, {{1, 1, 0}}), p.state(A, 0, {{1, 1, 0}});
        Shown s(g.finish(), p);
        CHECK(near(s.x(), 60));
        s.step(1), s.step(1);
        CHECK(near(s.x(), 20));
    }
    { // animations that are not there: not loaded, not in the list, or only movement. It tries again
        for (uint16_t animation : {4, 5, 6}) {
            Person p;
            p.state(A, animation, {{0, 1, 0}});
            Shown s(g.finish(), p);
            for (int i = 0; i < 70; ++i) s.step(1);
            CHECK(near(s.x(), 10));
        }
        Person p;
        p.state(A, 0, {{0, 1, 0}});
        loadedObject = nullptr;
        Shown s(g.finish(), p);
        CHECK(near(s.x(), 10));
        loadedObject = &clips;
        for (int i = 0; i < 31; ++i) s.step(1);
        CHECK(near(s.x(), 20));
        a.free(); // and it goes while it plays
        CHECK(near(s.x(), 10));
        s.step(1);
        CHECK(near(s.x(), 10));
    }
    loadedObject = nullptr;
}

// The graph of an occupation as it is in the files
static void occupationData() {
    constexpr uint32_t STATES = 0x40, SEEN = STATES + 3 * 0x48, POINTERS = SEEN, EXITS = POINTERS + 16, END = EXITS + 4 * 0x20;
    int malformed = 0;
    auto read = [&](bool valid, const std::function<void(Part&)>& change, const std::function<void(const Occupation&)>& expect = {}) {
        Part p{0, 1, std::vector<char>(END)};
        auto real = [&](uint32_t at, float v) { std::memcpy(&p.bytes[at], &v, 4); };
        p.put(0, 0x1011E), p.put(0x1C, 3), p.local(0x20, STATES), p.put(0x24, 4), p.local(0x28, EXITS), p.put(0x2C, 1), p.put(0x30, 2);
        p.put(STATES, 0), p.put(STATES + 4, 6 << 16), p.put(STATES + 8, 0xBEEB0007);
        p.put(STATES + 0x48, 1), p.put(STATES + 0x90, 1);
        const uint32_t counts[] {3, 1, 0};
        for (uint32_t i = 0, n = 0; i < 3; n += counts[i++]) {
            p.put(STATES + i * 0x48 + 0x40, counts[i]);
            if (counts[i]) p.local(STATES + i * 0x48 + 0x44, POINTERS + n * 4);
        }
        for (uint32_t i = 0; i < 4; ++i) {
            const uint32_t at = EXITS + i * 0x20;
            p.local(POINTERS + i * 4, at);
            p.put(at, i / 3), p.put(at + 4, i % 3), p.put(at + 0xC, i * 50), real(at + 0x14, float(i * 5));
        }
        p.put(EXITS + 0x14, 0xBEEBBEEB); // nobody set it
        change(p);
        GenericSection generic;
        ResolveSection* handlers[16] = {&generic};
        auto file = build({p});
        drm::Plan plan;
        CHECK(drm::decode(file.data(), file.size(), plan));
        SectionRecord record;
        CHECK(record.load<SectionRecord::Storage::NativeTable>(plan, file.data(), handlers, 1, [](uint32_t, ResolveSection&, uint32_t) {}));
        Occupation o;
        o.object = 5;
        CHECK(readOccupation(record, reinterpret_cast<uintptr_t>(record.get(0)->base()), uint32_t(p.bytes.size()), o) == valid);
        if (!valid) { ++malformed; CHECK(!o.object && o.states.empty()); }
        if (expect) expect(o);
    };
    read(true, [](Part&) {}, [](const Occupation& o) {
        CHECK(o.object == 0x11E && o.start == 1 && o.end == 2 && o.states.size() == 3 && o.exits.size() == 4);
        CHECK(o.states[0].kind == 0 && o.states[0].animation == 6 && o.states[0].otherAnimation == 7 && !o.states[0].firstExit && o.states[0].numExits == 3);
        CHECK(o.states[1].kind == 1 && o.states[1].animation == 0xFFFF && o.states[1].firstExit == 3 && o.states[1].numExits == 1 && !o.states[2].numExits);
        CHECK(o.exits[0].blend == 0 && o.exits[2].target == 2 && o.exits[2].weight == 100 && o.exits[2].blend == 10 && o.exits[3].target == 0 && o.exits[3].blend == 15);
    });
    auto unlink = [](Part& p, uint32_t site) {
        auto& f = p.fixups[0];
        for (size_t i = 0; i < f.size(); i += 2) if (f[i] == site) { p.put(site, f[i + 1]); f.erase(f.begin() + i, f.begin() + i + 2); return; }
    };
    auto move = [&](Part& p, uint32_t site, uint32_t to) { unlink(p, site), p.local(site, to); };
    read(true, [](Part& p) { p.put(EXITS + 0x14, 0x7F800000), p.put(EXITS + 0x34, 0x7FC00000); }, [](const Occupation& o) { CHECK(o.exits[0].blend == 0 && o.exits[1].blend == 0); });
    for (uint32_t count : {0u, 1u, 40u, UINT32_MAX}) read(false, [&](Part& p) { p.put(0x1C, count); });
    for (uint32_t count : {40u, 0x4001u, UINT32_MAX}) read(false, [&](Part& p) { p.put(STATES + 0x40, count); });
    read(false, [](Part& p) { p.put(0x2C, 3); });
    read(false, [](Part& p) { p.put(EXITS + 4, 3); });
    read(false, [&](Part& p) { move(p, 0x20, END - 0x48); });
    read(false, [&](Part& p) { move(p, POINTERS, END - 0x1C); });
    read(false, [&](Part& p) { move(p, STATES + 0x44, END - 8); });
    read(false, [](Part& p) { p.bytes.resize(0x3C), p.fixups[0].clear(); });
    for (uint32_t site : {0x20u, STATES + 0x44, POINTERS + 4}) read(false, [&](Part& p) { unlink(p, site); });
    std::printf("%zu-bit occupations passed, %d malformed\n", sizeof(void*) * 8, malformed);
}

static void checks() {
    occupationData();
    // The first round makes the reports, which stay
    for (auto test : {starts, conditions, triggers, blends, pipelines, walks, crouches, occupations, speeds, games, unloading, looks, faces, lips, component}) test();
    for (auto test : {starts, conditions, triggers, blends, pipelines, walks, crouches, occupations, speeds, games, unloading, looks, faces, lips, component}) balanced(test);
    std::printf("animation graphs ran\n");
}
}
