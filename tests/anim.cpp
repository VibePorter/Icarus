#include "render.h"
#include "heap.h"
#include "cdcAnim/AnimConvert.h"
#include "cdcAnim/AnimData.h"
#include "cdcAnim/AnimFragment.h"
#include "cdcAnim/AnimNodes/AnimFragmentNode.h"
#include "cdcKit/Animation/anitracker.h"
#include "cdcResource/AnimationSection.h"
#include "cdcResource/GenericSection.h"
#include "cdcWorld/Instance.h"
#include "cdcWorld/Object.h"
#include "cdcWorld/cdcWorldTypes.h"
#include <cmath>
#include <functional>

// The decoder fixture owns its node on the stack.
AnimComponentV2::AnimComponentV2(Instance* instance) : instance(instance) {}
AnimComponentV2::~AnimComponentV2() = default;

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

// Every table touches the next one, and the last one ends the section.
namespace graph {
constexpr uint32_t ROOT = 0, STATES = 0x18, EDGES = 0x7C, GROUPS = 0xEC, PIPE = 0xFC, NODES = 0x118, LINKS = 0x17C, PATH = 0x194,
                   DYNAMIC = 0x1B4, OTHER = 0x1DC, NODE = 0x1E4, EVENTS = 0x214, NESTED = 0x22C, NESTEDSTATES = 0x244, SIZE = 0x26C;
constexpr uint32_t state(uint32_t i) { return STATES + i * 0x14; }
constexpr uint32_t node(uint32_t i) { return NODES + i * 0x14; }

static Part fixture() {
    Part p{0, 0x771, std::vector<char>(SIZE)};
    for (uint32_t at = 0; at < PATH; at += 4) p.put(at, 0x5A000000 | at);
    p.put(ROOT, 5), p.local(ROOT + 4, STATES), p.put(ROOT + 8, 2), p.local(ROOT + 0xC, EDGES), p.put(ROOT + 0x14, 1);
    const uint32_t types[] = {0, 1, 4, 5, 0}, data[] = {PIPE, NESTED, OTHER, 0, PIPE};
    for (uint32_t i = 0; i < 5; ++i) {
        p.put(state(i) + 4, types[i]), p.put(state(i) + 8, 0);
        if (data[i]) p.local(state(i) + 8, data[i]);
    }
    p.put(EDGES + 0x28, 0), p.put(EDGES + 0x2C, 0);
    p.local(EDGES + 0x38 + 0x28, GROUPS), p.put(EDGES + 0x38 + 0x2C, 2);
    p.local(GROUPS, OTHER), p.put(GROUPS + 8, 0);

    p.put(PIPE, 5), p.put(PIPE + 4, 1), p.local(PIPE + 0x10, NODES), p.local(PIPE + 0x14, LINKS);
    const uint32_t kinds[] = {0, 3, 0, 1, 4}, names[] = {PATH, DYNAMIC, OTHER, OTHER, 0}, named[] = {NODE, NODE, OTHER, 0, 0};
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
    CHECK(is(g.states[2].data, OTHER) && g.states[2].type4 == dtp::AnimStateGraph::AnimPipeOrStateGraph_Fragment && !g.states[3].data);
    const auto& edge = g.edges[1];
    const uint32_t at = EDGES + 0x38;
    CHECK(!g.edges[0].conditionGroups28 && g.edges[0].dword34 == mark(EDGES + 0x34));
    CHECK(edge.fromIndex == mark(at) && edge.toIndex == mark(at + 4) && edge.enabled_maybe8 == uint8_t(at + 8) && edge.dwordC == mark(at + 0xC));
    CHECK(edge.trigger_maybe10 == uint16_t(mark(at + 0x10)) && edge.dword14 == mark(at + 0x14) && edge.dword24 == mark(at + 0x24));
    CHECK(edge.NumConditionGroups2C == 2 && edge.dword30 == mark(at + 0x30) && edge.dword34 == mark(at + 0x34));
    CHECK(is(edge.conditionGroups28[0].cond, OTHER) && edge.conditionGroups28[0].count4 == mark(GROUPS + 4));
    CHECK(!edge.conditionGroups28[1].cond && edge.conditionGroups28[1].count4 == mark(GROUPS + 12));

    const auto& pipe = *static_cast<const dtp::AnimGraphNode*>(g.states[0].data);
    CHECK(g.states[4].data == &pipe); // still shared
    CHECK(pipe.numNodes == 5 && pipe.numEdges == 1 && pipe.numInputs == mark(PIPE + 8) && pipe.numOutputs == mark(PIPE + 12) && pipe.dword18 == mark(PIPE + 0x18));
    CHECK(pipe.edges[0].srcNodeIndex == mark(LINKS) && pipe.edges[0].dstNodeInputIndex == mark(LINKS + 12) && pipe.edges[0].dword14 == mark(LINKS + 20));
    CHECK(pipe.nodes[1].dword0 == mark(node(1)) && pipe.nodes[1].dword10 == mark(node(1) + 0x10));
    CHECK(is(pipe.nodes[0].data, PATH) && is(pipe.nodes[2].data, OTHER) && is(pipe.nodes[2].namedNodeData, OTHER));
    CHECK(is(pipe.nodes[3].data, OTHER) && pipe.nodes[4].type4 == dtp::AnimGraphNode::NodeTypeEnum_Comment);
    const auto& fragment = *static_cast<const dtp::FragmentNode*>(pipe.nodes[0].namedNodeData);
    CHECK(pipe.nodes[1].namedNodeData == &fragment);
    float speed;
    std::memcpy(&speed, bytes + NODE + 0xC, 4);
    CHECK(fragment.extIndex == (0x6B000000 | NODE) && fragment.m_playspeed == speed && fragment.dword2C == (0x6B000000 | (NODE + 0x2C)));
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
    edit(true, [](Part& p) { p.put(node(3) + 4, 2); }); // the data of embedded nodes is not interpreted

    const uint32_t tables[] = {ROOT + 4, ROOT + 0xC, EDGES + 0x38 + 0x28, PIPE + 0x10, PIPE + 0x14, NODE + 0x10, NODE + 0x14};
    for (uint32_t site : tables) {
        edit(false, [=](Part& p) { unlink(p, site); });
        edit(false, [=](Part& p) { unlink(p, site), p.local(site, SIZE - 4); });   // leaves the section
        edit(false, [=](Part& p) { unlink(p, site), p.local(site, EDGES + 2); });  // unaligned
    }
    for (uint32_t site : {ROOT + 4, ROOT + 0xC, state(0) + 8, state(1) + 8, state(2) + 8, EDGES + 0x38 + 0x28, GROUPS, PIPE + 0x10, PIPE + 0x14,
                          node(0) + 8, node(0) + 0xC, node(2) + 0xC, node(3) + 8, NODE + 0x10, NODE + 0x14, NESTED + 4, NESTEDSTATES + 8})
        edit(false, [=](Part& p) { unlink(p, site), p.put(site, OTHER); });         // offset without a relocation
    for (uint32_t site : {ROOT, ROOT + 8, EDGES + 0x38 + 0x2C, PIPE, PIPE + 4, NODE + 0x18, NODE + 0x1C, NESTED})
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
    const uint32_t sizes[][2] = {{state(1) + 8, 0x18}, {state(0) + 8, 0x1C}, {node(0) + 0xC, 0x30}, {PIPE + 0x14, 0x18}};
    for (const auto& entry : sizes)
        for (bool valid : {true, false})
            edit(valid, [&](Part& p) {
                p.bytes.resize(SIZE + entry[1] - (valid ? 0 : 4));
                unlink(p, entry[0]), p.local(entry[0], SIZE);
            });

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
    AnimFragmentNode node(&component, &fragment);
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
    AnimFragmentNode node(&component, &fragment);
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
    run(frames(), true, switching);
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
