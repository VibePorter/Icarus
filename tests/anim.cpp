#include "render.h"
#include "heap.h"
#include "face_fixture.h"
#include "cdcAnim/AnimNodes/AnimFaceFxNode.h"
#include "cdcAnim/AnimNodes/AnimOccupationNode.h"
#include "game/Actor/Occupations.h"
#include "cdcResource/CharacterData.h"
#include "cdcAnim/AnimConvert.h"
#include "cdcAnim/AnimGraph.h"
#include "cdc/dtp/npcmovement.h"
#include "cdc/dtp/animation.h"
#include "cdc/dtp/objectbasedata.h"
#include "cdcAnim/AnimData.h"
#include "cdcAnim/AnimFragment.h"
#include "cdcAnim/AnimNodes/AnimAdditiveNode.h"
#include "cdcAnim/AnimNodes/AnimFragmentNode.h"
#include "cdcKit/Animation/anitracker.h"
#include "cdcResource/AnimationSection.h"
#include "game/Actor/LookAtPlayer.h"
#include "game/Animation/AnimNodes/AnimAdditiveLookAtNode.h"
#include "game/dtp/objecttypes/globaldatabase.h"
#include "game/script/game/AnimConditions.h"
#include "cdcResource/GenericSection.h"
#include "cdcWorld/Instance.h"
#include "cdcWorld/Object.h"
#include "cdcWorld/cdcWorldTypes.h"
#include "cdcWorld/CollisionWorld.h"
#include <cmath>
#include <functional>

void COLLISION_BodyGeometry(cdc::VectorArg, cdc::VectorArg, const CollisionQuery&, CollisionBodyGeometry&) {} // no world
static int actorAnswer; // to conditions of the game
int AnimConditionOfActor(const dtp::TransitionCondition&) { return actorAnswer; }
static Object* loadedObject; // number 0x11E
const Object* OCCUPATION_Object(uint32_t number) { return number == 0x11E ? loadedObject : nullptr; }
std::shared_ptr<const Occupation> OCCUPATION_Of(const Instance&, AnimGraphHost::Place&) { return nullptr; }

constexpr uint32_t ANIMATION = 2, ID = 0x55;
constexpr uint32_t BONES = 0x60, MASKS = 0x68, LENGTHS = 0x70, VALUES = 0xA0, BYTES = 0x100;

static void half(Part& p, uint32_t at, uint32_t v) { p.bytes[at] = char(v); p.bytes[at + 1] = char(v >> 8); }
static void real(Part& p, uint32_t at, float v) { uint32_t w; std::memcpy(&w, &v, 4); p.put(at, w); }

static Part fixture(uint32_t keys) {
    Part p{ANIMATION, ID, std::vector<char>(BYTES)};
    half(p, 0x30, ID);
    half(p, 0x32, keys);
    half(p, 0x34, 10); // time per key
    p.bytes[0x36] = 3; // segments
    p.put(0x3C, 0x3C3C3C3C);
    p.put(0x4C, 0x4C4C4C4C);
    p.local(0x44, LENGTHS);
    p.local(0x50, BONES);
    p.local(0x54, MASKS);
    p.local(0x58, LENGTHS);
    p.local(0x5C, VALUES);
    for (uint32_t i = 0; i < 3; ++i) half(p, BONES + i * 2, 20 + i); // the last bone does not exist
    return p;
}
static Part pose() {
    Part p = fixture(1);
    half(p, MASKS + 2, 0x11); // rotation x, translation x
    half(p, MASKS + 4, 0x02); // rotation y
    half(p, MASKS + 6, 0x04);
    for (uint32_t i = 0; i < 4; ++i) real(p, VALUES + 4 + i * 4, float(i + 1) / 4);
    return p;
}
// 4 keys. Every kind of channel, the last one ends both tables.
static uint32_t lengthsEnd, valuesEnd, linearAt;
static Part frames() {
    Part p = fixture(4);
    half(p, MASKS + 2, 0x33); // rotation x and y, translation x and y
    half(p, MASKS + 4, 0x01);
    half(p, MASKS + 6, 0x01);
    uint32_t l = LENGTHS, v = VALUES + 4;
    auto word = [&](uint32_t x) { half(p, l, x); l += 2; };
    word(0), word(0); // floats: 0, .1, .2, .3
    for (int i = 0; i < 4; ++i, v += 4) real(p, v, float(i) / 10);
    word(0), word(1); // fixed point: 0, .25, .5, .75
    for (int i = 0; i < 4; ++i, v += 2) half(p, v, i * 1024);
    word(1); // constant
    real(p, v, 5), v += 4;
    word(2), word(0), word(3); // 1, then +2 over two keys, then +4 over one
    word(2 | 1 << 8);
    for (float f : {1.f, 2.f, 4.f}) real(p, v, f), v += 4;
    linearAt = l;
    word(2), word(1), word(2); // fixed point: 0, then +.75 over three keys
    word(3);
    half(p, v, 0), half(p, v + 2, 3072), v += 4;
    word(1); // constant, for the missing bone
    real(p, v, 9), v += 4;
    lengthsEnd = l;
    valuesEnd = v;
    return p;
}

struct Handler {
    AnimationSection section;
    ResolveSection* list[16]{};
    Handler() { list[ANIMATION] = &section; }
    bool load(SectionRecord& record, const Part& part) {
        auto bytes = build({part});
        drm::Plan plan;
        CHECK(drm::decode(bytes.data(), bytes.size(), plan));
        return record.load<storage>(plan, bytes.data(), list, 1, [](uint32_t, ResolveSection&, uint32_t) {});
    }
};

static bool near(float a, float b) { return std::fabs(a - b) < 1e-5f; }

#include "anim_graphs.h"

// Every table touches the next one, and the last one ends the section.
namespace graph {
constexpr uint32_t ROOT = 0, STATES = 0x18, EDGES = 0x7C, GROUPS = 0xEC, PIPE = 0xFC, NODES = 0x118, LINKS = 0x17C, PATH = 0x194,
                   DYNAMIC = 0x1B4, OTHER = 0x1DC, NODE = 0x1E4, EVENTS = 0x214, NESTED = 0x22C, NESTEDSTATES = 0x244,
                   CONDITIONS = 0x26C, VALUE = 0x294, CALL = 0x2B8, ARGS = 0x2BC, SYMBOL = 0x2C4, SIZE = 0x2D8;
constexpr uint32_t state(uint32_t i) { return STATES + i * 0x14; }
constexpr uint32_t node(uint32_t i) { return NODES + i * 0x14; }

static Part fixture() {
    Part p{0, 0x771, std::vector<char>(SIZE)};
    for (uint32_t at = 0; at < PATH; at += 4) p.put(at, 0x5A000000 | at);
    p.put(ROOT, 5), p.local(ROOT + 4, STATES), p.put(ROOT + 8, 2), p.local(ROOT + 0xC, EDGES), p.put(ROOT + 0x14, 1);
    const uint32_t types[] = {0, 1, 4, 5, 0}, data[] = {PIPE, NESTED, NODE, 0, PIPE};
    for (uint32_t i = 0; i < 5; ++i) {
        p.put(state(i) + 4, types[i]), p.put(state(i) + 8, 0);
        if (data[i]) p.local(state(i) + 8, data[i]);
    }
    p.put(EDGES + 0x28, 0), p.put(EDGES + 0x2C, 0);
    p.local(EDGES + 0x38 + 0x28, GROUPS), p.put(EDGES + 0x38 + 0x2C, 2);
    p.local(GROUPS, CONDITIONS), p.put(GROUPS + 4, 2), p.put(GROUPS + 8, 0), p.put(GROUPS + 12, 0);
    // One condition of the game, which calls a script, and one of the engine
    p.put(CONDITIONS, 0xB), p.put(CONDITIONS + 4, 1), p.local(CONDITIONS + 8, VALUE), p.put(CONDITIONS + 0xC, 1), p.local(CONDITIONS + 0x10, ARGS);
    p.put(CONDITIONS + 0x14, 4);
    p.put(VALUE + 0x1C, 0x02000000), p.local(VALUE + 0x20, CALL), p.put(CALL, 0xADD3);
    p.put(ARGS, 0x77), p.local(ARGS + 4, SYMBOL), p.put(SYMBOL + 0x10, 9);

    p.put(PIPE + 8, 1), p.local(PIPE + 0x18, EVENTS); // one binding
    p.put(PIPE, 5), p.put(PIPE + 4, 1), p.local(PIPE + 0x10, NODES), p.local(PIPE + 0x14, LINKS);
    const uint32_t kinds[] = {0, 3, 0, 1, 4}, names[] = {PATH, DYNAMIC, OTHER, PIPE, 0}, named[] = {NODE, NODE, OTHER, 0, 0};
    for (uint32_t i = 0; i < 5; ++i) {
        p.put(node(i) + 4, kinds[i]), p.put(node(i) + 8, 0), p.put(node(i) + 0xC, 0);
        if (names[i]) p.local(node(i) + 8, names[i]);
        if (named[i]) p.local(node(i) + 0xC, named[i]);
    }
    std::strcpy(p.bytes.data() + PATH, "cdc\\dtp\\animnodes\\Fragment.dtp");
    std::strcpy(p.bytes.data() + DYNAMIC, "dtp\\animnodes\\DynamicFragment.dtp");
    std::strcpy(p.bytes.data() + OTHER, "other");
    for (uint32_t at = NODE; at < NESTED; at += 4) p.put(at, 0x6B000000 | at);
    p.local(NODE + 0x10, EVENTS), p.local(NODE + 0x14, EVENTS + 8), p.put(NODE + 0x18, 1), p.put(NODE + 0x1C, 2);

    // The nested graph refers to the first one and to itself
    p.put(NESTED, 2), p.local(NESTED + 4, NESTEDSTATES);
    p.put(NESTEDSTATES + 4, 1), p.local(NESTEDSTATES + 8, ROOT);
    p.put(NESTEDSTATES + 0x18, 1), p.local(NESTEDSTATES + 0x1C, NESTED);
    return p;
}

static void check(const dtp::AnimStateGraph& g, const char* bytes) {
    auto is = [&](const void* pointer, uint32_t at) { return pointer == bytes + at; };
    auto mark = [](uint32_t at) { return 0x5A000000 | at; };
    CHECK(g.numStates == 5 && g.numEdges == 2 && g.primaryOutputIndex == mark(0x10) && g.doInstantiateSubgraphs);
    for (uint32_t i = 0; i < 5; ++i)
        CHECK(g.states[i].dword0 == mark(state(i)) && g.states[i].dwordC == mark(state(i) + 0xC) && g.states[i].dword10 == mark(state(i) + 0x10));
    CHECK(g.states[2].type4 == dtp::AnimStateGraph::AnimPipeOrStateGraph_Fragment && !g.states[3].data);
    const auto& edge = g.edges[1];
    const uint32_t at = EDGES + 0x38;
    CHECK(!g.edges[0].conditionGroups28 && g.edges[0].id == mark(EDGES + 0x34));
    CHECK(edge.fromIndex == mark(at) && edge.toIndex == mark(at + 4) && edge.enabled_maybe8 == uint8_t(at + 8) && edge.dwordC == mark(at + 0xC));
    CHECK(edge.trigger_maybe10 == uint16_t(mark(at + 0x10)) && edge.useCurve == uint8_t(mark(at + 0x10) >> 16) && edge.freezeOld == uint8_t(at + 0x14) && edge.freezeNew == uint8_t((at + 0x14) >> 8) &&
          edge.curve == mark(at + 0x18) && edge.dword24 == mark(at + 0x24));
    CHECK(edge.NumConditionGroups2C == 2 && edge.dword30 == mark(at + 0x30) && edge.id == mark(at + 0x34));
    CHECK(edge.conditionGroups28[0].count4 == 2 && !edge.conditionGroups28[1].cond && !edge.conditionGroups28[1].count4);
    const auto *conditions = edge.conditionGroups28[0].cond;
    CHECK(conditions[0].type == 0xB && conditions[0].negate == 1 && conditions[0].numArgs == 1);
    CHECK(conditions[0].value->type == 2 && conditions[0].value->call[0] == 0xADD3);
    CHECK(conditions[0].args[0].descriptor == 0x77 && conditions[0].args[0].data[4] == 9);
    CHECK(conditions[1].type == 4 && !conditions[1].negate);

    const auto& pipe = *static_cast<const dtp::AnimGraphNode*>(g.states[0].data);
    CHECK(g.states[4].data == &pipe); // still shared
    CHECK(pipe.numNodes == 5 && pipe.numEdges == 1 && pipe.numInputs == 1 && pipe.numOutputs == mark(PIPE + 12) && is(pipe.bindings, EVENTS));
    CHECK(pipe.edges[0].srcNodeIndex == mark(LINKS) && pipe.edges[0].dstNodeInputIndex == mark(LINKS + 12) && pipe.edges[0].dword14 == mark(LINKS + 20));
    CHECK(pipe.nodes[1].dword0 == mark(node(1)) && pipe.nodes[1].dword10 == mark(node(1) + 0x10));
    CHECK(is(pipe.nodes[0].data, PATH) && is(pipe.nodes[2].data, OTHER) && is(pipe.nodes[2].namedNodeData, OTHER));
    CHECK(pipe.nodes[3].data == &pipe && pipe.nodes[4].type4 == dtp::AnimGraphNode::NodeTypeEnum_Comment);
    const auto& fragment = *static_cast<const dtp::FragmentNode*>(pipe.nodes[0].namedNodeData);
    CHECK(pipe.nodes[1].namedNodeData == &fragment && g.states[2].data == &fragment);
    float speed;
    std::memcpy(&speed, bytes + NODE + 0xC, 4);
    CHECK(fragment.extIndex == (0x6B000000 | NODE) && fragment.m_playspeed == speed && fragment.dynamicSlot == (0x6B000000 | (NODE + 0x2C)));
    CHECK(is(fragment.m_loopTriggers, EVENTS) && is(fragment.m_endTriggers, EVENTS + 8) && fragment.m_loopTriggerCount == 1 && fragment.m_endTriggerCount == 2);

    const auto& nested = *static_cast<const dtp::AnimStateGraph*>(g.states[1].data);
    CHECK(nested.numStates == 2 && !nested.edges && nested.states[0].data == &g && nested.states[1].data == &nested);
}

static uint32_t malformed;
static void run(const Part& p, bool valid, const std::function<void(dtp::AnimStateGraph&, const char*)>& expect = {}) {
    GenericSection generic;
    ResolveSection* handlers[16] = {&generic};
    auto bytes = build({p});
    drm::Plan plan;
    CHECK(drm::decode(bytes.data(), bytes.size(), plan));
    SectionRecord record;
    CHECK(record.load<storage>(plan, bytes.data(), handlers, 1, [](uint32_t, ResolveSection&, uint32_t) {}));
    auto* payload = static_cast<char*>(record.get(0)->base());
    AnimGraphStorage graphs;
    dtp::AnimStateGraph *result = nullptr, *again = nullptr;
    const auto address = reinterpret_cast<uintptr_t>(payload);
    CHECK(graphs.convert(record, address, result) == valid && !!result == valid);
    CHECK(graphs.convert(record, address, again) == valid && again == result);
    CHECK(!native || !std::memcmp(payload, p.bytes.data(), p.bytes.size()));
    if (valid && expect) {
        expect(*result, payload);
        if (!native) expect(*reinterpret_cast<dtp::AnimStateGraph*>(payload), payload); // the engine uses it in place
    }
    malformed += !valid;
}

static void unlink(Part& p, uint32_t site) {
    auto& f = p.fixups[0];
    for (size_t i = 0; i < f.size(); i += 2) if (f[i] == site) { f.erase(f.begin() + i, f.begin() + i + 2); p.put(site, 0); return; }
    CHECK(false);
}

static void checks() {
    for (int i = 0; i < 2; ++i) run(fixture(), true, check);
    auto edit = [](bool valid, const std::function<void(Part&)>& change, const std::function<void(dtp::AnimStateGraph&, const char*)>& expect = {}) {
        Part p = fixture();
        change(p);
        run(p, valid, expect);
    };
    edit(true, [](Part& p) { for (uint32_t site : {ROOT, ROOT + 8}) p.put(site, 0); }, [](dtp::AnimStateGraph& g, const char*) { CHECK(!g.numStates && !g.numEdges); });
    edit(true, [](Part& p) { unlink(p, state(0) + 8); }, [](dtp::AnimStateGraph& g, const char*) { CHECK(!g.states[0].data && g.states[4].data); });
    // What cannot be read of a condition is left out, x86 has the zero in place
    for (uint32_t site : {VALUE + 0x20, CONDITIONS + 8})
        edit(true, [=](Part& p) { unlink(p, site); }, [](dtp::AnimStateGraph& g, const char*) {
            CHECK(!native || !g.edges[1].conditionGroups28[0].cond[0].value);
        });
    for (uint32_t site : {ARGS + 4, CONDITIONS + 0x10})
        edit(true, [=](Part& p) { unlink(p, site); });
    edit(true, [](Part& p) { p.put(CONDITIONS + 0xC, 200); });
    // Bindings that are not all there are left out
    for (uint32_t count : {100u, 0x20000001u, UINT32_MAX})
        edit(true, [=](Part& p) { p.put(PIPE + 8, count); }, [](dtp::AnimStateGraph& g, const char*) {
            CHECK(!native || !static_cast<const dtp::AnimGraphNode*>(g.states[0].data)->bindings);
        });
    // The setting of an AutoHosted node is there
    for (bool valid : {true, false})
        edit(valid, [=](Part& p) {
            p.bytes.resize(SIZE + 0x24);
            std::strcpy(p.bytes.data() + SIZE, "dtp\\animnodes\\AutoHosted.dtp");
            unlink(p, node(2) + 8), p.local(node(2) + 8, SIZE);
            unlink(p, node(2) + 0xC), p.local(node(2) + 0xC, valid ? SIZE + 0x20 : SIZE + 0x24);
        });

    // Embedded nodes hold a graph
    edit(true, [](Part& p) { p.put(node(3) + 4, 2), unlink(p, node(3) + 8), p.local(node(3) + 8, NESTED); },
         [](dtp::AnimStateGraph& g, const char*) {
             const auto& pipe = *static_cast<const dtp::AnimGraphNode*>(g.states[0].data);
             CHECK(pipe.nodes[3].data == g.states[1].data); // shared with the state
         });
    edit(true, [](Part& p) { unlink(p, node(3) + 8); }, [](dtp::AnimStateGraph& g, const char*) {
        CHECK(!static_cast<const dtp::AnimGraphNode*>(g.states[0].data)->nodes[3].data);
    });
    for (uint32_t type : {1u, 2u}) edit(false, [=](Part& p) { p.put(node(3) + 4, type), unlink(p, node(3) + 8), p.local(node(3) + 8, SIZE - 8); });

    const uint32_t tables[] = {ROOT + 4, ROOT + 0xC, EDGES + 0x38 + 0x28, PIPE + 0x10, PIPE + 0x14, GROUPS};
    for (uint32_t site : tables) {
        edit(false, [=](Part& p) { unlink(p, site); });
        edit(false, [=](Part& p) { unlink(p, site), p.local(site, SIZE - 4); });   // leaves the section
        edit(false, [=](Part& p) { unlink(p, site), p.local(site, EDGES + 2); });  // unaligned
    }
    for (uint32_t site : {NODE + 0x10, NODE + 0x14}) { // triggers have two bytes each
        edit(false, [=](Part& p) { unlink(p, site); });
        for (uint32_t count : {2u, 3u}) edit(count == 2, [=](Part& p) { p.put(site + 8, count), unlink(p, site), p.local(site, SIZE - 4); });
        edit(false, [=](Part& p) { unlink(p, site), p.local(site, EVENTS + 1); });
    }
    for (uint32_t type : {2u, 3u}) // transient and exit states have one, or no data
        for (uint32_t at : {SIZE - 2, SIZE - 1, 0u})
            edit(at != SIZE - 1, [=](Part& p) { p.put(state(2) + 4, type), unlink(p, state(2) + 8); if (at) p.local(state(2) + 8, at); });
    for (uint32_t site : {ROOT + 4, ROOT + 0xC, state(0) + 8, state(1) + 8, state(2) + 8, EDGES + 0x38 + 0x28, GROUPS, PIPE + 0x10, PIPE + 0x14,
                          node(0) + 8, node(0) + 0xC, node(2) + 0xC, node(3) + 8, NODE + 0x10, NODE + 0x14, NESTED + 4, NESTEDSTATES + 8})
        edit(false, [=](Part& p) { unlink(p, site), p.put(site, OTHER); });         // offset without a relocation
    for (uint32_t site : {ROOT, ROOT + 8, EDGES + 0x38 + 0x2C, GROUPS + 4, PIPE, PIPE + 4, NODE + 0x18, NODE + 0x1C, NESTED})
        for (uint32_t count : {200u, 0x20000001u, UINT32_MAX}) edit(false, [=](Part& p) { p.put(site, count); });
    for (uint32_t site : {state(0) + 8, state(1) + 8, node(0) + 0xC})
        edit(false, [=](Part& p) { unlink(p, site), p.local(site, SIZE - 8); });
    edit(false, [](Part& p) { p.put(state(3) + 4, 6); });
    edit(false, [](Part& p) { p.put(node(4) + 4, 5); });
    edit(false, [](Part& p) { unlink(p, node(2) + 8); });                           // no type name
    edit(false, [](Part& p) { unlink(p, node(0) + 0xC); });                         // no fragment data
    edit(false, [](Part& p) { p.put(SIZE - 4, 0x78787878); unlink(p, node(2) + 8), p.local(node(2) + 8, SIZE - 4); }); // endless name
    edit(false, [](Part& p) { p.bytes.resize(0x14); p.fixups[0].clear(); });

    // Blocks of zeros behind the others, once complete and once a word short
    const uint32_t sizes[][2] = {{state(1) + 8, 0x18}, {state(0) + 8, 0x1C}, {node(0) + 0xC, 0x30}, {state(2) + 8, 0x30}, {PIPE + 0x14, 0x18}};
    for (const auto& entry : sizes)
        for (bool valid : {true, false})
            edit(valid, [&](Part& p) {
                p.bytes.resize(SIZE + entry[1] - (valid ? 0 : 4));
                unlink(p, entry[0]), p.local(entry[0], SIZE);
            });

    // Pipelines inside pipelines, up to a limit
    for (uint32_t depth : {64u, 65u}) {
        constexpr uint32_t step = 0x1C + 0x14; // a pipeline with one node
        Part nest{0, 0x773, std::vector<char>(0x2C + depth * step)};
        nest.put(0, 1), nest.local(4, 0x18), nest.local(0x18 + 8, 0x2C); // a state graph with one state
        for (uint32_t i = 0; i < depth; ++i) {
            const uint32_t at = 0x2C + i * step;
            nest.put(at, 1), nest.local(at + 0x10, at + 0x1C), nest.put(at + 0x1C + 4, 1);
            if (i + 1 < depth) nest.local(at + 0x1C + 8, at + step);
        }
        run(nest, depth == 64);
    }

    // A long chain of graphs must not exhaust the stack
    constexpr uint32_t length = 50000, stride = 0x2C;
    Part chain{0, 0x772, std::vector<char>(length * stride)};
    for (uint32_t i = 0; i < length; ++i) {
        const uint32_t at = i * stride;
        chain.put(at, 1), chain.local(at + 4, at + 0x18), chain.put(at + 0x1C, 1);
        if (i + 1 < length) chain.local(at + 0x20, at + stride);
    }
    run(chain, true, [=](dtp::AnimStateGraph& g, const char*) {
        uint32_t count = 0;
        for (auto* at = &g; at; at = static_cast<dtp::AnimStateGraph*>(at->states[0].data)) ++count;
        CHECK(count == length);
    });

    SectionRecord record;
    AnimGraphStorage graphs;
    dtp::AnimStateGraph* none;
    CHECK(!graphs.convert(record, 0, none) && !none);
    std::printf("%u malformed state graphs\n", malformed);
}
}

// Which animation a graph starts with
namespace select {
using dtp::AnimGraphNode;
using dtp::AnimStateGraph;

constexpr uint32_t OUT = ~0u;
static int answer; // of the condition that the graphs ask
static int condition(const dtp::TransitionCondition& asked) { CHECK(asked.type == 0xB); return answer; }

static void checks() {
    static char autoHosted[] = "dtp\\animnodes\\AutoHosted.dtp", fragmentType[] = "cdc\\dtp\\animnodes\\Fragment.dtp",
                overlay[] = "cdc\\dtp\\animnodes\\OverlayPose.dtp";
    dtp::FragmentNode first {}, second {};
    first.extIndex = 4, first.m_playspeed = 2.0f;
    second.extIndex = 8, second.m_playspeed = 1.0f;
    uint32_t hostedNumber = 0; // offset of the number of the hosted graph
    // Settings: hosted graph 0, then animation 12 and animation 7 of the list
    uint16_t ext[] = {0, 0, 0, 12, 0, 7};
    auto *settings = reinterpret_cast<dtp::AnimGraphExt*>(ext);

    auto node = [](AnimGraphNode::NodeTypeEnum type, void *data, void *named = nullptr) {
        AnimGraphNode::Node n {};
        n.type4 = type, n.data = data, n.namedNodeData = named;
        return n;
    };
    auto pipeline = [](AnimGraphNode& graph, AnimGraphNode::Node *nodes, uint32_t numNodes, AnimGraphNode::Edge *edges, uint32_t numEdges) {
        graph = {};
        graph.nodes = nodes, graph.numNodes = numNodes, graph.edges = edges, graph.numEdges = numEdges;
    };
    auto states = [](AnimStateGraph& graph, AnimStateGraph::State *list, uint32_t count) {
        graph = {};
        graph.states = list, graph.numStates = count;
    };
    AnimGraphNode::Edge fromNode0[] = {{0, 0, OUT, 0}}, throughOverlay[] = {{OUT, 0, 0, 0}, {0, 0, OUT, 0}};

    // The hosted graph changes its input, which is what the AutoHosted node gets
    AnimGraphNode::Node overlayNode[] = {node(AnimGraphNode::NodeTypeEnum_AnimNode, overlay)};
    AnimGraphNode hostedPipe;
    pipeline(hostedPipe, overlayNode, 1, throughOverlay, 2);
    AnimStateGraph::State hostedState[] = {{0, AnimStateGraph::AnimPipeOrStateGraph_AnimPipe, &hostedPipe}};
    AnimStateGraph hosted;
    states(hosted, hostedState, 1);

    AnimGraphNode::Node normal[] = {node(AnimGraphNode::NodeTypeEnum_AnimNode, fragmentType, &first),
                                    node(AnimGraphNode::NodeTypeEnum_AnimNode, autoHosted, &hostedNumber)};
    AnimGraphNode::Edge normalEdges[] = {{0, 0, 1, 0}, {1, 0, OUT, 0}};
    AnimGraphNode::Node other[] = {node(AnimGraphNode::NodeTypeEnum_AnimNode, fragmentType, &second)};
    AnimGraphNode normalPipe, otherPipe;
    pipeline(normalPipe, normal, 2, normalEdges, 2);
    pipeline(otherPipe, other, 1, fromNode0, 1);

    // It starts in a transient state, which asks a question
    AnimStateGraph::State bodyStates[] = {{0, AnimStateGraph::AnimPipeOrStateGraph_AnimPipe, &otherPipe},
                                          {0, AnimStateGraph::AnimPipeOrStateGraph_TransientState},
                                          {0, AnimStateGraph::AnimPipeOrStateGraph_AnimPipe, &normalPipe}};
    dtp::TransitionCondition yes {0xB, 0}, no {0xB, 1};
    AnimStateGraph::Edge::ConditionalAndGroup ifYes[] = {{&yes, 1}}, ifNot[] = {{&no, 1}};
    AnimStateGraph::Edge transitions[2] {};
    for (auto& edge : transitions) edge.fromIndex = 1, edge.enabled_maybe8 = 1, edge.NumConditionGroups2C = 1;
    transitions[0].toIndex = 0, transitions[0].conditionGroups28 = ifYes;
    transitions[1].toIndex = 2, transitions[1].conditionGroups28 = ifNot;
    AnimStateGraph body;
    states(body, bodyStates, 3);
    body.primaryOutputIndex = 1, body.edges = transitions, body.numEdges = 2;

    AnimGraphNode::Node outer[] = {node(AnimGraphNode::NodeTypeEnum_EmbeddedState, &body)};
    AnimGraphNode rootPipe;
    pipeline(rootPipe, outer, 1, fromNode0, 1);
    AnimStateGraph::State rootState[] = {{0, AnimStateGraph::AnimPipeOrStateGraph_AnimPipe, &rootPipe}};
    AnimStateGraph root;
    states(root, rootState, 1);

    dtp::AnimGraphRootRef rootRef {&root, settings}, hostedRef {&hosted, settings};
#ifdef ICARUS_NATIVE_RESOURCES
    rootRef.extSize = hostedRef.extSize = sizeof ext;
#endif
    dtp::ObjectBaseData data {};
    data.hasAnimGraph = 1, data.pAnimGraph = &rootRef;
    data.numHostedAnimGraphs = 1, data.pHostedAnimGraphs = &hostedRef;

    auto chosen = [&] { return AnimGraph_Choose(data, condition).animation; };
    answer = 0;
    CHECK(chosen() == 12 && AnimGraph_Choose(data, condition).speed == 2.0f);
    answer = 1;
    CHECK(chosen() == 7);
    answer = -1; // not understood: the negated condition does not hold either
    CHECK(chosen() == -1);
    answer = 0;
    transitions[1].trigger_maybe10 = 3; // waits for an event
    CHECK(chosen() == -1);
    transitions[1].trigger_maybe10 = 0, transitions[1].enabled_maybe8 = 0;
    CHECK(chosen() == -1);
    transitions[1].enabled_maybe8 = 1;

    // Conditions of the engine compare a variable, and nothing sets one
    dtp::TransitionCondition variable {};
    variable.type = 3, variable.variable = 0x68;
    ifNot[0] = {&variable, 1};
    const float numbers[] = {-1.0f, 0.0f, 1.0f};
    const bool expected[5][3] = {{false, false, true}, {false, true, true}, {false, true, false}, {true, true, false}, {true, false, false}};
    for (uint32_t comparison = 0; comparison < 5; ++comparison)
        for (uint32_t i = 0; i < 3; ++i) {
            variable.comparison = comparison, variable.compare = numbers[i];
            ifYes[0] = {&yes, 1};
            answer = 0;
            CHECK(chosen() == (expected[comparison][i] ? 12 : -1));
        }
    variable.type = 4; // whether it is set: it is not, whatever else the condition says
    ifNot[0] = {&variable, 1};
    CHECK(chosen() == -1);
    variable.negate = 1;
    CHECK(chosen() == 12);
    variable.negate = 0, variable.type = 3;
    variable.comparison = 2, variable.compare = 0;
    variable.variable = 0x86; // a global one
    CHECK(chosen() == -1);
    variable.variable = 0x68, variable.negate = 1;
    CHECK(chosen() == -1);
    ifNot[0] = {&no, 1};
    ifYes[0] = {&yes, 1};

    ext[0] = 1; // no such hosted graph
    CHECK(chosen() == -1);
    ext[0] = 0;
    ext[2] = 1; // the library
    CHECK(chosen() == 12 && AnimGraph_Choose(data, condition).list == 1);
    ext[2] = 2; // a random set
    CHECK(chosen() == -1);
    ext[2] = 0;
    body.primaryOutputIndex = 3;
    CHECK(chosen() == -1);
    body.primaryOutputIndex = 1;
    hostedState[0] = {0, AnimStateGraph::AnimPipeOrStateGraph_StateGraph, &root}; // in a circle
    CHECK(chosen() == -1);
    bodyStates[1].data = nullptr;
    transitions[1].toIndex = 1; // and one through transient states
    CHECK(chosen() == -1);
#ifdef ICARUS_NATIVE_RESOURCES
    rootRef.extSize = 2; // the settings leave their section
    transitions[1].toIndex = 2;
    CHECK(chosen() == -1);
#endif
    // The walking system gives the pose for standing
    static char smartMovement[] = "dtp\\animnodes\\SmartMovement.dtp";
    AnimGraphNode::Node walking[] = {node(AnimGraphNode::NodeTypeEnum_AnimNode, smartMovement)};
    pipeline(normalPipe, walking, 1, fromNode0, 1);
    hostedState[0] = {0, AnimStateGraph::AnimPipeOrStateGraph_AnimPipe, &hostedPipe};
    bodyStates[1].data = nullptr;
    body.primaryOutputIndex = 2;
    CHECK(chosen() == -1);
    const auto walked = AnimGraph_Choose(data, condition, {9, 1});
    CHECK(walked.animation == 9 && walked.list == 1);

    // A Hosted node asks which graph to run with its slot
    static char hostedType[] = "cdc\\dtp\\animnodes\\Hosted.dtp";
    static uint32_t slotAsked = 3;
    AnimGraphNode::Node asking[] = {node(AnimGraphNode::NodeTypeEnum_AnimNode, hostedType, &slotAsked)};
    pipeline(normalPipe, asking, 1, fromNode0, 1);
    AnimGraphNode::Node direct[] = {node(AnimGraphNode::NodeTypeEnum_AnimNode, fragmentType, &second)};
    pipeline(hostedPipe, direct, 1, fromNode0, 1);
    static dtp::HostedSlot slots[] = {{3, 0}};
    static dtp::NpcMovement npc {};
    npc.numSlots = 1, npc.slots = slots;
#ifdef ICARUS_NATIVE_RESOURCES
    data.movement = &npc;
#else
    data.TuneDataPtr = &npc;
#endif
    CHECK(chosen() == 7);
    slots[0].graph = 1; // no such hosted graph
    CHECK(chosen() == -1);
    slots[0] = {2, 0}; // the slot is not in the table
    CHECK(chosen() == -1);
    slots[0] = {1, 0}, slotAsked = 1; // the game fills this one as it runs
    CHECK(chosen() == -1);

    data.hasAnimGraph = 0;
    CHECK(chosen() == -1);
    std::printf("animation graph choices passed\n");
}
}

// The movement data of an NPC: which set of it applies, and its animation for standing
namespace movement {
constexpr uint32_t SETS = 0x544, SET = 0xC0, VALUES = SETS + 2 * SET, ANIMS = VALUES + 8, SLOTS = ANIMS + 4, IDLES = SLOTS + 8, SIZE = IDLES + 4;

static Part fixture() {
    Part p{0, 0x774, std::vector<char>(SIZE)};
    p.put(0x53C, 2), p.local(0x540, SETS);
    for (uint32_t i = 0; i < 2; ++i) {
        const uint32_t at = SETS + i * SET;
        p.put(at + 0x40, 1), p.put(at + 0x4C, 1), p.put(at + 0x64, 1); // the first two fit anything
        p.put(at + 0x58 + 4, 1), p.local(at + 0x58 + 8, VALUES + i * 4);
        p.local(at + 0x90, ANIMS + i * 2);
        p.local(at + 0xA0, IDLES + i * 2);
    }
    p.put(VALUES, 3), p.put(VALUES + 4, 0); // AI states
    p.put(ANIMS, 4 | 28 << 16);
    p.put(IDLES, 15 | 32 << 16);
    p.put(0x480, 1), p.local(0x484, SLOTS), p.put(SLOTS, 3), p.put(SLOTS + 4, 1);
    return p;
}

static void check(const Part& p, const std::function<void(const dtp::NpcMovement*)>& expect) {
    GenericSection generic;
    ResolveSection* handlers[16] = {&generic};
    auto bytes = build({p});
    drm::Plan plan;
    CHECK(drm::decode(bytes.data(), bytes.size(), plan));
    SectionRecord record;
    CHECK(record.load<storage>(plan, bytes.data(), handlers, 1, [](uint32_t, ResolveSection&, uint32_t) {}));
    AnimGraphStorage storage_;
    expect(storage_.movement(record, reinterpret_cast<uintptr_t>(record.get(0)->base())));
    if (!native) expect(static_cast<const dtp::NpcMovement*>(record.get(0)->base())); // the engine uses it in place
}

static void unlink(Part& p, uint32_t site) {
    auto& f = p.fixups[0];
    for (size_t i = 0; i < f.size(); i += 2) if (f[i] == site) { f.erase(f.begin() + i, f.begin() + i + 2); p.put(site, 0); return; }
    CHECK(false);
}

static void checks() {
    check(fixture(), [](const dtp::NpcMovement* m) {
        CHECK(m && m->numSets == 2 && m->numSlots == 1 && m->slots[0].slot == 3 && m->slots[0].graph == 1);
        CHECK(MovementStanding(*m, 0).animation == 32 && MovementStanding(*m, 3).animation == 15);
        CHECK(MovementStanding(*m, 0).pose == 28 && MovementStanding(*m, 3).pose == 4);
        CHECK(MovementStanding(*m, 7).animation == 15); // neither names it, the first one wins
        CHECK(!MovementStanding(*m, 0).list);
    });
    auto edit = [](const std::function<void(Part&)>& change, int32_t expected) {
        Part p = fixture();
        change(p);
        check(p, [=](const dtp::NpcMovement* m) { CHECK(m && MovementStanding(*m, 0).animation == expected); });
    };
    edit([](Part& p) { p.put(SETS + SET + 0x64, 0); }, 15);                 // disabled
    edit([](Part& p) { p.put(SETS + 0x58, 1); }, 32);                       // fitting anything counts less
    edit([](Part& p) { p.put(SETS + 0x40, 0); }, 32);                       // that set names nothing
    // The first criterion is compared with zero. In a state that neither set names, it decides.
    for (bool zero : {true, false}) {
        Part p = fixture();
        p.put(SETS + 0x40, 0), p.put(SETS + 0x44, 1), p.local(SETS + 0x48, zero ? VALUES + 4 : VALUES); // names 0 or 3
        check(p, [=](const dtp::NpcMovement* m) { CHECK(m && MovementStanding(*m, 7).animation == (zero ? 15 : 32)); });
    }
    edit([](Part& p) { p.put(SETS + 0x4C, 0), p.put(SETS + 0x50, 1), p.local(SETS + 0x54, VALUES); }, 32); // another value
    {
        Part p = fixture();
        p.put(SETS + SET + 0x9C, 1);
        check(p, [](const dtp::NpcMovement* m) { CHECK(m && MovementStanding(*m, 0).animation == 32 && MovementStanding(*m, 0).list == 1); });
    }
    // Without an idle animation the start of standing is all there is
    { // nothing to move without a pose
        Part p = fixture();
        unlink(p, SETS + SET + 0x90);
        check(p, [](const dtp::NpcMovement* m) { CHECK(m && MovementStanding(*m, 0).animation == 32 && MovementStanding(*m, 0).pose == -1); });
    }
    edit([](Part& p) { p.put(IDLES, 15 | 0xFFFFu << 16); }, 28);
    edit([](Part& p) { unlink(p, SETS + SET + 0xA0); }, 28);
    edit([](Part& p) { p.put(IDLES, 15 | 0xFFFFu << 16), p.put(ANIMS, 4 | 0xFFFFu << 16); }, -1); // neither
    edit([](Part& p) { unlink(p, SETS + SET + 0xA0), unlink(p, SETS + SET + 0x90); }, -1);

    // The settings are in another file, which may be missing
    for (bool there : {true, false})
        check([=] {
            Part p = fixture();
            p.bytes.resize(there ? 0x6F4 : 0x6F0);
            if (there) p.byId(0x6F0, 0, 0x999);
            return p;
        }(), [=](const dtp::NpcMovement* m) {
            CHECK(m);
#ifdef ICARUS_NATIVE_RESOURCES
            CHECK(m->settings == (there ? 0x999 : 0));
#else
            if (there) CHECK(!m->settings);
#endif
        });
    { // Loops for walking: some that are chosen by weight, or one for each direction
        Part p = fixture();
        const uint32_t at = uint32_t(p.bytes.size()), set = SETS + SET;
        p.bytes.resize(at + 2 * 16 + 6 * 8 + 4);
        p.put(at + 80, 21 | 22 << 16);
        for (uint32_t i = 0; i < 2; ++i) {
            const uint32_t loop = at + i * 16;
            p.put(loop, 1), p.put(loop + 4, 1), p.local(loop + 8, at + 80 + i * 2), real(p, loop + 12, i ? 1.f : 3.f);
        }
        for (uint32_t i = 0; i < 6; ++i) p.put(at + 32 + i * 8, 0), p.local(at + 36 + i * 8, at + 80 + (i ? 0 : 2));
        p.put(set + 0x68, 2), p.put(set + 0x6C, 2), p.local(set + 0x70, at);
        check(p, [](const dtp::NpcMovement* m) {
            CHECK(m && MovementWalking(*m, 0, 0).animation == 21 && MovementWalking(*m, 0, .74f).animation == 21 && MovementWalking(*m, 0, .76f).animation == 22);
            CHECK(MovementWalking(*m, 0, 1).animation == 22 && MovementWalking(*m, 0, 0).list == 1);
            CHECK(MovementWalking(*m, 3, 0).animation == -1 && MovementStanding(*m, 0).animation == 32); // the other set has none
        });
        Part runs = p; // only the other set is for running, and has no loops
        runs.put(SETS + 0x40, 0), runs.put(SETS + 0x44, 1), runs.local(SETS + 0x48, VALUES);
        check(runs, [](const dtp::NpcMovement* m) { CHECK(m && MovementWalking(*m, 7, 0).animation == 21 && MovementWalking(*m, 7, 0, true).animation == -1); });
        Part directions = p;
        unlink(directions, set + 0x70);
        directions.put(set + 0x68, 1), directions.local(set + 0x70, at + 32);
        check(directions, [](const dtp::NpcMovement* m) { CHECK(m && MovementWalking(*m, 0, 0).animation == 22 && !MovementWalking(*m, 0, 0).list); });
        unlink(directions, at + 36);
        check(directions, [](const dtp::NpcMovement* m) { CHECK(m && MovementWalking(*m, 0, 0).animation == -1); });
        p.put(set + 0x68, 0);
        check(p, [](const dtp::NpcMovement* m) { CHECK(m && MovementWalking(*m, 0, 0).animation == -1); });
        if (native) for (uint32_t count : {0u, 7u, 0x10000001u}) { // malformed ones cost only the walking
            p.put(set + 0x68, 2), p.put(set + 0x6C, count);
            check(p, [](const dtp::NpcMovement* m) { CHECK(m && MovementWalking(*m, 0, 0).animation == -1 && MovementStanding(*m, 0).animation == 32); });
        }
    }
    // What does not look like it is left alone
    if (!native) return;
    for (auto change : std::initializer_list<std::function<void(Part&)>>{
             [](Part& p) { p.put(0x53C, 0); }, [](Part& p) { p.put(0x53C, 65); }, [](Part& p) { p.put(0x53C, 3); },
             [](Part& p) { unlink(p, 0x540); }, [](Part& p) { unlink(p, 0x540), p.local(0x540, SIZE - 4); },
             [](Part& p) { p.put(SETS + 0x5C, 5000); }, [](Part& p) { unlink(p, SETS + 0x60); },
             [](Part& p) { p.bytes.resize(0x540); p.fixups[0].clear(); }}) {
        Part p = fixture();
        change(p);
        check(p, [](const dtp::NpcMovement* m) { CHECK(!m); });
    }
}


}

// The second list of animations of an object
namespace library {
static Part fixture() {
    Part p{0, 0x775, std::vector<char>(8 + 2 * 12)};
    p.local(0, 8), p.put(4, 2);
    p.put(8, 261), p.put(8 + 12, 414);
    return p;
}

static void check(const Part& p, bool valid) {
    GenericSection generic;
    ResolveSection* handlers[16] = {&generic};
    auto bytes = build({p});
    drm::Plan plan;
    CHECK(drm::decode(bytes.data(), bytes.size(), plan));
    SectionRecord record;
    CHECK(record.load<storage>(plan, bytes.data(), handlers, 1, [](uint32_t, ResolveSection&, uint32_t) {}));
    AnimGraphStorage storage_;
    const auto* list = storage_.library(record, reinterpret_cast<uintptr_t>(record.get(0)->base()));
    CHECK(!!list == valid);
    if (valid) CHECK(list->count == 2 && list->animations[0].animID == 261 && list->animations[1].animID == 414);
    if (valid && !native) {
        const auto* inPlace = static_cast<const dtp::AnimLibrary*>(record.get(0)->base());
        CHECK(inPlace->count == 2 && inPlace->animations[1].animID == 414);
    }
}

static void checks() {
    check(fixture(), true);
    if (!native) return;
    Part p = fixture();
    p.put(4, 0);
    check(p, false);
    p.put(4, 3); // leaves the section
    check(p, false);
    p = fixture();
    p.fixups[0].clear();
    p.put(0, 8); // no relocation
    check(p, false);
}
}

// Data beside the graphs: random sets, and the tune data of two kinds of objects
namespace objects {
static void unlink(Part& p, uint32_t site) {
    auto& f = p.fixups[0];
    for (size_t i = 0; i < f.size(); i += 2) if (f[i] == site) { f.erase(f.begin() + i, f.begin() + i + 2); p.put(site, 0); return; }
    CHECK(false);
}

static void with(const Part& p, const std::function<void(const SectionRecord&, AnimGraphStorage&, uintptr_t)>& use) {
    GenericSection generic;
    ResolveSection* handlers[16] = {&generic};
    auto bytes = build({p});
    drm::Plan plan;
    CHECK(drm::decode(bytes.data(), bytes.size(), plan));
    SectionRecord record;
    CHECK(record.load<storage>(plan, bytes.data(), handlers, 1, [](uint32_t, ResolveSection&, uint32_t) {}));
    AnimGraphStorage graphs;
    use(record, graphs, reinterpret_cast<uintptr_t>(record.get(0)->base()));
}

static void sets() {
    auto fixture = [] {
        Part p{0, 0x776, std::vector<char>(16 + 2 * 12 + 4)};
        p.put(0, 2), p.local(4, 16); // the second set is empty
        for (uint32_t i = 0; i < 2; ++i) p.put(16 + i * 12, i | 0xABCD0000), p.local(20 + i * 12, 40 + i * 2), real(p, 24 + i * 12, i + .5f);
        p.put(40, 7 | 9 << 16);
        return p;
    };
    auto check = [](const dtp::AnimRandomSet* s) {
        CHECK(s && s[0].count == 2 && !s[1].count && !s[0].entries[0].list && s[0].entries[1].list == 1);
        CHECK(*s[0].entries[0].animation == 7 && *s[0].entries[1].animation == 9 && s[0].entries[1].weight == 1.5f);
    };
    with(fixture(), [=](const SectionRecord& record, AnimGraphStorage& graphs, uintptr_t at) {
        check(graphs.randomSets(record, at, 2));
        if (!native) check(reinterpret_cast<const dtp::AnimRandomSet*>(at));
        CHECK(!graphs.randomSets(record, 0, 2) && !graphs.randomSets(record, at, 0) && !graphs.randomSets(record, at, 6) && !graphs.randomSets(record, at, UINT32_MAX));
        CHECK(!graphs.randomSets(record, at + 2, 1));
    });
    for (auto change : std::initializer_list<std::function<void(Part&)>>{
             [](Part& p) { p.put(0, 3); }, [](Part& p) { p.put(0, 0x20000000); }, [](Part& p) { p.put(8, 1); },
             [](Part& p) { unlink(p, 4); }, [](Part& p) { p.fixups[0].clear(); }}) {
        Part p = fixture();
        change(p);
        with(p, [](const SectionRecord& record, AnimGraphStorage& graphs, uintptr_t at) { CHECK(!graphs.randomSets(record, at, 2)); });
    }
    Part p = fixture(); // an entry without a number is left out
    unlink(p, 20);
    with(p, [](const SectionRecord& record, AnimGraphStorage& graphs, uintptr_t at) {
        const auto* s = graphs.randomSets(record, at, 2);
        CHECK(s && !s[0].entries[0].animation && *s[0].entries[1].animation == 9);
    });
}

static void tuneData() {
    auto header = [](Part& p, uint32_t family) { p.put(0, family << 16), p.put(4, 0x3B00B); };
    auto delays = [=](uint32_t size = 0x28) {
        Part p{0, 0x777, std::vector<char>(size)};
        header(p, 0x5A);
        p.put(8, 1), p.local(0xC, 0x10), p.put(0x10, 0x30), p.put(0x14, 1), real(p, 0x18, 2), real(p, 0x1C, 4);
        return p;
    };
    auto idle = [=](uint32_t size = 0x72) {
        Part p{0, 0x778, std::vector<char>(size)};
        header(p, 0x55);
        p.put(0x68, 0xCD0001), p.local(0x6C, size - 2), half(p, size - 2, 21);
        return p;
    };
    auto read = [](const Part& p, bool hasDelays, bool hasIdle) {
        with(p, [=](const SectionRecord& record, AnimGraphStorage& graphs, uintptr_t at) {
            dtp::ObjectBaseData data {};
            data.TuneDataPtr = reinterpret_cast<void*>(at);
            if (native || !hasDelays) CHECK(!graphs.delays(record, at) == !hasDelays);
            if (native || !hasIdle) CHECK(!graphs.idle(record, at) == !hasIdle);
#ifdef ICARUS_NATIVE_RESOURCES
            data.animDelays = graphs.delays(record, at), data.animIdle = graphs.idle(record, at);
#endif
            if (const auto* d = hasDelays ? AnimGraph_Delays(data) : nullptr)
                CHECK(d->count == 1 && d->entries[0].transition == 0x30 && d->entries[0].enabled && d->entries[0].min == 2 && d->entries[0].max == 4);
            else CHECK(!hasDelays);
            if (const auto* i = hasIdle ? AnimGraph_Idle(data) : nullptr) CHECK(i->list == 1 && *i->animation == 21);
            else CHECK(!hasIdle);
            CHECK(!graphs.delays(record, 0) && !graphs.idle(record, 0));
        });
    };
    read(delays(), true, false);
    read(idle(), false, true);
    Part p = delays();
    p.put(4, 0x1234), read(p, false, false); // not tune data
    p = delays(), p.put(8, 2), read(p, false, false);
    p = delays(), p.put(8, 0), read(p, false, false);
    p = delays(), unlink(p, 0xC), p.put(0xC, 0x10), read(p, false, false);
    p = idle(), unlink(p, 0x6C), read(p, false, false);
    p = idle(), unlink(p, 0x6C), p.bytes.resize(0x6C), read(p, false, false);
}

// Sets of bones in the base data of an object
static void bones() {
    constexpr uint32_t SETS = 0xA8, RANGES = 0xCC, SIZE = 0xEC;
    auto fixture = [] {
        Part p{0, 0x775, std::vector<char>(SIZE)};
        p.put(0xA0, 3), p.local(0xA4, SETS);
        p.put(SETS, 0x5A5A0002), p.put(SETS + 4, 4), p.local(SETS + 8, RANGES);
        p.put(SETS + 12, 0), p.put(SETS + 16, 0); // without a range
        p.put(SETS + 24, 255), p.put(SETS + 28, 1), p.local(SETS + 32, RANGES);
        real(p, RANGES, .5f), p.put(RANGES + 4, 2 | 5 << 16);
        real(p, RANGES + 8, 1), p.put(RANGES + 12, 7 | 4 << 16); // the other way round, and over the first one
        real(p, RANGES + 16, .25f), p.put(RANGES + 20, 9 | 200 << 16); // more than there are
        real(p, RANGES + 24, 1), p.put(RANGES + 28, 8 | 8 << 16);
        return p;
    };
    using Edit = std::function<void(Part&)>;
    auto check = [&](bool valid, const Edit& edit, const std::function<void(const BoneSets&)>& expect = {}, uint32_t numBones = 12) {
        Part p = fixture();
        edit(p);
        with(p, [&](const SectionRecord& record, AnimGraphStorage&, uintptr_t address) {
            BoneSets out;
            CHECK(convertBoneSets(record, address, numBones, out) == valid && (valid || out.table.empty()));
            if (expect) expect(out);
        });
    };
    check(true, [](Part&) {}, [](const BoneSets& s) {
        CHECK(s.table.size() == BoneSets::count && s.table[0] && !s.table[1] && s.table[2] && s.table[255]);
        const float expected[13] {0, 0, .5f, .5f, 1, 1, 1, 1, 1, .25f, .25f, .25f, 0};
        for (int32_t bone = 0; bone < 13; ++bone) {
            CHECK(BoneSet_GetWeight(s.table[2], bone) == expected[bone] && !BoneSet_GetWeight(s.table[0], bone));
            CHECK(BoneSet_GetWeight(s.table[255], bone) == (bone >= 2 && bone <= 5 ? .5f : 0) && BoneSet_GetWeight(nullptr, bone) == 1);
        }
        CHECK(s.table[2][1].firstBone == 2 && s.table[2][1].lastBone == 3 && s.table[2][3].lastBone == 11 && s.table[2][4].lastBone == -1);
        Object object {};
        CHECK(!AnimGraph_BoneSet(object, 2));
        object.boneSets = s.table.data();
        CHECK(AnimGraph_BoneSet(object, 2) == s.table[2] && !AnimGraph_BoneSet(object, 1));
        CHECK(!AnimGraph_BoneSet(object, 256) && !AnimGraph_BoneSet(object, 0xFFFF));
    });
    check(true, [](Part& p) { p.put(0xA0, 0); }, [](const BoneSets& s) { CHECK(s.table.empty()); });
    check(false, [](Part&) {}, {}, 0);
    for (uint32_t count : {UINT32_MAX, 0x20000001u, 7u}) {
        check(false, [=](Part& p) { p.put(0xA0, count); });
        check(false, [=](Part& p) { p.put(SETS + 4, count); });
    }
    check(false, [](Part& p) { p.put(SETS, 256); });
    check(false, [](Part& p) { p.fixups[0].clear(); });
    check(false, [](Part& p) { p.fixups[0].clear(), p.put(0xA4, SETS), p.put(SETS + 8, RANGES); });
    check(false, [](Part& p) { p.bytes.resize(0xA4), p.fixups[0].clear(); });
}

static void checks() { sets(); tuneData(); bones(); }
}

using Check = std::function<void(AnimFragment&)>;
static void run(const Part& part, bool valid, const Check& check = {}) {
    Handler h;
    SectionRecord record, again;
    const bool loaded = h.load(record, part);
    CHECK(loaded == (valid || !native)); // x86 uses the payload unchecked
    if (loaded) {
        AnimFragment converted {};
        converted.mAnimID = -1;
        CHECK(convertAnimFragment(record, 0, converted) == valid);
        CHECK(valid || (converted.mAnimID == -1 && !converted.mValueDataPtr));
        if (valid) {
            const auto handle = h.section.FindResource(ID);
            auto& fragment = *static_cast<AnimFragment*>(h.section.GetBasePointer(handle));
            const auto* bytes = static_cast<const char*>(h.section.GetResolveBasePointer(handle));
            CHECK(aniTracker[handle].animationData == &fragment);
            CHECK(!std::memcmp(&fragment, &converted, sizeof(fragment)) && (!native || !std::memcmp(bytes, part.bytes.data(), BYTES)));
            CHECK(fragment.mAnimID == ID && fragment.mTimePerKey == 10 && fragment.mSegmentCount == 3);
            CHECK(fragment.dword3C == 0x3C3C3C3C && fragment.dword4C == 0x4C4C4C4C && !fragment.mExtraChannelDataPtr);
            CHECK(reinterpret_cast<const char*>(fragment.mExtraChannelLengthPtr) == bytes + LENGTHS && fragment.mBoneIDsDataPtr[2] == 22);
            if (check) check(fragment);
            CHECK(h.load(again, part) && !again.get(0)->fresh && ANITRACKER_GetRefCount(handle) == 2);
            record.clear();
            CHECK(h.section.GetBasePointer(handle) == &fragment);
            char junk[4]{1};
            h.section.HandleResourceData(handle, junk, 4, UINT32_MAX - 1);
        }
    }
    record.clear();
    again.clear();
    CHECK(h.section.FindResource(ID) == UINT32_MAX && gNumLoadedAnimations == 0);
}

// Decodes with the engine's node into bones 1 and 0
static void decode(AnimFragment& fragment, float time, const std::function<void(AnimSegment&, AnimSegment&)>& check) {
    Segment segments[2]{};
    segments[0].pivot = {100, 101, 102, 0};
    segments[1].pivot = {200, 201, 202, 0};
    dtp::BoneMapEntry entries[2]{{20, 1}, {21, 0}};
    dtp::BoneMap bones{2, 0, entries};
    dtp::Model model{};
    model.oldNumSegments = 2;
    model.oldSegmentList = segments;
    model.boneMap = &bones;
    const auto blocks = heapBlocks;
    {
    AnimComponentV2 component(nullptr);
    AnimFragmentNode node(&component, &fragment, false);
    AnimPose pose;
    pose.AllocSegs(2, nullptr, 0);
    pose.ClearSegValues(0);
    AnimUpdateData update{};
    update.dt = time;
    node.Update(&update);
    AnimContextData context{nullptr, &model, nullptr, 1, &pose};
    node.PrePhysics(&context);
    check(pose.buffer->segments[1], pose.buffer->segments[0]);
    }
    CHECK(heapBlocks == blocks); // the node owns its bone map and decoders
}

// Movement on top of a pose: what both mention adds up, the rest keeps the offset of the model
static void additive(AnimFragment& pose, AnimFragment& movement) {
    Segment segments[2]{};
    segments[0].pivot = {100, 101, 102, 0};
    segments[1].pivot = {200, 201, 202, 0};
    dtp::BoneMapEntry entries[2]{{20, 1}, {21, 0}};
    dtp::BoneMap bones{2, 0, entries};
    dtp::Model model{};
    model.oldNumSegments = 2;
    model.oldSegmentList = segments;
    model.boneMap = &bones;
    const auto blocks = heapBlocks;
    {
    AnimComponentV2 component(nullptr);
    AnimFragmentNode base(&component, &pose, false), delta(&component, &movement, false);
    AnimAdditiveNode sum(&component, false);
    sum.SetInput(0, &base);
    sum.SetInput(1, &delta);
    AnimPose alone, both;
    for (AnimPose *p : {&alone, &both}) { p->AllocSegs(2, nullptr, 0); p->ClearSegValues(0); }
    AnimContextData context{nullptr, &model, nullptr, 1, &alone};
    base.PrePhysics(&context);
    context.pose = &both;
    sum.PrePhysics(&context);
    // Added to itself, so every channel is doubled. The second bone is the one of the fragment's first.
    const auto& one = alone.buffer->segments[1];
    const auto& two = both.buffer->segments[1];
    CHECK(near(two.rot.x, 2 * one.rot.x) && near(two.rot.y, 2 * one.rot.y));
    }
    CHECK(heapBlocks == blocks);
}

// Switches between a loaded animation and ones that are missing
static void switching(AnimFragment& fragment) {
    dtp::AnimEntry animations[3]{};
    animations[0].animID = ID;
    animations[1].animID = ID + 1; // not loaded
    Object object{};
    object.numAnims = 3;
    object.animations = animations;
    alignas(Instance) static char storage[sizeof(Instance)]; // only the object is used
    auto* instance = reinterpret_cast<Instance*>(storage);
    instance->object = &object;
    AnimComponentV2 component(instance);
    AnimFragmentNode node(&component, &fragment, false);
    dtp::Model model{};
    AnimPose pose;
    pose.AllocSegs(2, nullptr, 0);
    for (uint16_t index : {1, 2, 0, 1}) {
        pose.ClearSegValues(0);
        node.SetAnimData(index, true);
        AnimUpdateData update{};
        update.dt = 5;
        node.Update(&update);
        if (index == 0) continue; // decoded elsewhere
        AnimContextData context{nullptr, &model, nullptr, 1, &pose};
        node.PrePhysics(&context);
        CHECK(pose.buffer->segments[0].rot.IsZero3() && pose.buffer->segments[1].trans.IsZero3());
    }
}

int main() {
    ANITRACKER_Init();
    graph::checks();
    select::checks();
    movement::checks();
    library::checks();
    objects::checks();
    running::checks();
    run(frames(), true, switching);
    run(pose(), true, [](AnimFragment& f) { additive(f, f); });
    run(pose(), true, [](AnimFragment& f) {
        decode(f, 0, [](AnimSegment& a, AnimSegment& b) {
            CHECK(a.rot.x == .25f && a.rot.y == 0 && a.trans.x == .5f && a.trans.y == 201 && a.trans.z == 202);
            CHECK(b.rot.y == .75f && b.rot.x == 0 && b.trans.x == 100);
        });
    });
    run(frames(), true, [](AnimFragment& f) {
        // Key 2 blends keys 1 and 2 at half
        decode(f, 25, [](AnimSegment& a, AnimSegment& b) {
            CHECK(near(a.rot.x, .15f) && near(a.rot.y, .375f) && near(a.trans.x, 5) && near(a.trans.y, 2.5f) && near(a.trans.z, 202));
            CHECK(near(b.rot.x, .375f) && near(b.trans.x, 100));
        });
        decode(f, 35, [](AnimSegment& a, AnimSegment& b) { // keys 2 and 3
            CHECK(near(a.rot.x, .25f) && near(a.trans.y, 5) && near(b.rot.x, .625f));
        });
    });
    // Tables may end with the section
    Part exact = frames();
    exact.bytes.resize(valuesEnd);
    { Handler h; SectionRecord r; AnimFragment f; CHECK(h.load(r, exact) && convertAnimFragment(r, 0, f)); }

    auto bad = [](Part p, const std::function<void(Part&)>& edit) { edit(p); run(p, false); };
    auto move = [](Part& p, uint32_t site, uint32_t offset) {
        auto& f = p.fixups[0];
        for (size_t i = 0; i < f.size(); i += 2) if (f[i] == site) { f[i + 1] = offset; return; }
        CHECK(false);
    };
    bad(pose(), [](Part& p) { p.bytes.resize(0x5C); p.fixups[0].clear(); });       // short header
    bad(pose(), [](Part& p) { half(p, 0x32, 0); });                                // no keys
    bad(pose(), [](Part& p) { half(p, 0x32, 0x8000); });
    bad(pose(), [](Part& p) { p.bytes[0x36] = char(251); });                       // more segments than the bone map holds
    bad(pose(), [&](Part& p) { move(p, 0x50, BYTES - 4); });                       // bones
    bad(pose(), [&](Part& p) { move(p, 0x54, BYTES - 6); });                       // masks
    bad(pose(), [&](Part& p) { move(p, 0x54, MASKS + 1); });
    bad(pose(), [&](Part& p) { move(p, 0x5C, BYTES - 16); });                      // values
    bad(pose(), [&](Part& p) { move(p, 0x5C, VALUES + 2); });
    bad(pose(), [](Part& p) { p.fixups[0].clear(); });                             // no tables
    bad(frames(), [](Part& p) { p.bytes.resize(valuesEnd - 4); });
    bad(frames(), [&](Part& p) { // lengths end with the section
        p.bytes.insert(p.bytes.end(), p.bytes.begin() + LENGTHS, p.bytes.begin() + lengthsEnd - 2);
        move(p, 0x58, BYTES);
    });
    bad(frames(), [](Part& p) { half(p, linearAt + 4, 1); });                      // no steps
    bad(frames(), [](Part& p) { half(p, linearAt + 4, 0xFFFF); });
    bad(frames(), [](Part& p) { p.bytes[linearAt + 6] = 2; });                     // lengths end before the last key
    bad(frames(), [](Part& p) { // more linear channels than decoders
        half(p, MASKS + 2, 0x7F);
        for (uint32_t i = 0; i < 7; ++i) { half(p, LENGTHS + i * 8, 2); half(p, LENGTHS + i * 8 + 2, 1); half(p, LENGTHS + i * 8 + 4, 2); half(p, LENGTHS + i * 8 + 6, 3); }
    });
    std::printf("%zu-bit animation conversion passed\n", sizeof(void*) * 8);
}
