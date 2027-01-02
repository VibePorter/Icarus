#include "render.h"
#include "cdcObjects/Highlight.h"
#include "cdcObjects/ObjectScreen.h"
#include "cdcObjects/SectionMotion.h"
#include "cdcObjects/SectionPlace.h"
#include "cdcObjects/UberObjectConvert.h"
#include "cdcObjects/UberObjectState.h"
#include "cdcObjects/UberObjectUse.h"
#include "cdcRender/DrawGroups.h"
#include <functional>
#include <optional>
#include <string>

// Uber objects from serialized properties. Offsets are written out here, apart from the engine's.
using Words = std::vector<uint32_t>;
struct Cond { int32_t section; uint32_t kind, sub, value; };
struct Query { std::vector<Cond> conditions; bool any = false, invert = false, missing = false; };
struct Act { uint32_t kind; Words args; std::optional<uint32_t> pointsTo = {}; std::optional<uint32_t> stage = {}; };
struct If { uint32_t bit; bool wanted; Act act; };
struct Trans { uint32_t trigger = 0; int32_t target = 0; uint32_t value = 0; std::vector<std::pair<uint32_t, bool>> flags;
    uint32_t options = 0, animation = 0xFFFF; int32_t chance = 0; std::optional<Query> query; std::string message; };
struct State { Words transitions; std::vector<Act> enter, leave; std::vector<If> enterIf, leaveIf; };
struct Use { uint32_t kind = 0; float range = 0; uint32_t axis = 0; bool facing = false; std::vector<char> playerActions; };
struct Screen { uint32_t kind, index; std::optional<uint32_t> description; };
struct Motion { uint32_t bone, axis; float from, to, speed, acceleration; };
struct Effect { uint32_t kind; Words args; std::vector<std::optional<Query>> queries; };
struct Stage { uint32_t kind, limit; std::vector<Effect> effects; bool keeps = false; uint32_t type = 0; bool otherType = false; std::vector<char> parts, groups; };
struct Section { std::vector<State> states; std::vector<Trans> transitions; uint32_t initial = 0; std::vector<char> flags; Use use; std::vector<Screen> screens; std::vector<Motion> motions; int32_t attachedTo = -1; Words stages; float health = 0; };
struct Command { int32_t section; uint32_t kind; uint32_t arg = 0; uint32_t value = 0; Words more; std::optional<uint32_t> pointsTo = {}; };
struct Handler { std::vector<Command> commands; std::vector<std::optional<Query>> queries; };
struct Reaction { uint32_t kind; int32_t section, subject; uint32_t bit = 0, value = 0; bool once = false; uint32_t object = 0; std::vector<std::optional<Query>> queries; };
struct Object { std::vector<Section> sections; std::vector<Handler> handlers; std::vector<Reaction> reactions; std::vector<Query> queries; Use use; std::vector<Stage> stages; float health = 0; };

constexpr uint32_t head = 0xC4; // size of the properties, sections follow
static uint32_t bits(float f) { uint32_t u; std::memcpy(&u, &f, 4); return u; }

struct Writer {
    Part part{0, 1, std::vector<char>(head)};
    uint32_t stagesAt = 0;
    uint32_t reserve(size_t bytes) {
        const auto at = uint32_t(part.bytes.size());
        part.bytes.resize(at + (bytes + 3) / 4 * 4);
        return at;
    }
    template<class T, class F> void array(uint32_t owner, uint32_t count, uint32_t pointer, uint32_t stride, const std::vector<T>& list, F write) {
        part.put(owner + count, uint32_t(list.size()));
        if (list.empty()) return;
        const auto at = reserve(stride * list.size());
        part.local(owner + pointer, at);
        for (size_t i = 0; i < list.size(); ++i) write(at + uint32_t(i) * stride, list[i]);
    }
    void query(uint32_t at, const Query& q) {
        part.bytes[at + 4] = q.invert;
        part.put(at + 8, q.any);
        if (q.missing) return;
        if (q.conditions.empty()) part.local(at + 0x10, reserve(0)); // empty but there, the last one ends the section
        array(at, 0xC, 0x10, 0x10, q.conditions, [&](uint32_t c, const Cond& cond) {
            part.put(c, uint32_t(cond.section)), part.put(c + 4, cond.kind), part.put(c + 8, cond.sub), part.put(c + 0xC, cond.value);
        });
    }
    void queryAt(uint32_t site, const std::optional<Query>& q) {
        if (!q) return;
        const auto at = reserve(0x14);
        part.local(site, at);
        query(at, *q);
    }
    void pointTo(uint32_t site, const std::optional<uint32_t>& value) {
        if (!value) return;
        const auto at = reserve(4);
        part.local(site, at), part.put(at, *value);
    }
    void act(uint32_t at, const Act& a) {
        part.put(at, a.kind);
        for (size_t i = 0; i < a.args.size(); ++i) part.put(at + 4 + uint32_t(i) * 4, a.args[i]);
        pointTo(at + 4, a.pointsTo);
        if (a.stage) part.local(at + 4, stagesAt + *a.stage * 0x34);
    }
    void use(uint32_t at, const Use& u) {
        part.put(at, u.kind), part.put(at + 4, bits(u.range)), part.put(at + 0x1C, u.axis);
        part.bytes[at + 0x18] = u.facing;
        array(at, 0x24, 0x20, 1, u.playerActions, [&](uint32_t a, char id) { part.bytes[a] = id; });
    }
    void section(uint32_t at, const Section& s) {
        use(at + 0x120, s.use);
        uint32_t transitions = 0;
        array(at, 0x14, 0x18, 0x40, s.transitions, [&](uint32_t t, const Trans& trans) {
            if (&trans == &s.transitions[0]) transitions = t;
            part.put(t + 4, uint32_t(trans.target)), part.put(t + 0x18, trans.trigger), part.put(t + 0x1C, trans.value);
            part.put(t + 0x28, trans.animation << 16), part.put(t + 0x2C, uint32_t(trans.chance));
            part.bytes[t + 0x3C] = char(trans.options);
            queryAt(t + 0x1C, trans.query);
            if (!trans.message.empty()) {
                const auto text = reserve(trans.message.size() + 1);
                std::memcpy(part.bytes.data() + text, trans.message.c_str(), trans.message.size() + 1);
                part.local(t + 0x1C, text);
            }
            array(t, 0x34, 0x38, 8, trans.flags, [&](uint32_t f, const std::pair<uint32_t, bool>& flag) {
                part.put(f, flag.first);
                part.bytes[f + 4] = flag.second;
            });
        });
        array(at, 0xC, 0x10, 0x34, s.states, [&](uint32_t w, const State& state) {
            array(w, 0xC, 0x10, 4, state.transitions, [&](uint32_t p, uint32_t i) { part.local(p, transitions + i * 0x40); });
            auto acts = [&](uint32_t o, const std::vector<Act>& list) { array(w, o, o + 4, 0x3C, list, [&](uint32_t a, const Act& x) { act(a, x); }); };
            auto ifs = [&](uint32_t o, const std::vector<If>& list) {
                array(w, o, o + 4, 0x44, list, [&](uint32_t a, const If& x) { part.bytes[a] = x.wanted; part.put(a + 4, x.bit); act(a + 8, x.act); });
            };
            acts(0x14, state.enter), acts(0x1C, state.leave), ifs(0x24, state.enterIf), ifs(0x2C, state.leaveIf);
        });
        part.put(at + 0x1C, s.initial);
        array(at, 0x20, 0x24, 1, s.flags, [&](uint32_t f, char v) { part.bytes[f] = v; });
        part.bytes[at + 0x28] = 3;
        array(at, 0x4C, 0x48, 0xC, s.screens, [&](uint32_t e, const Screen& screen) {
            part.put(e, screen.kind), part.put(e + 4, screen.index);
            if (!screen.description) return;
            const auto word = reserve(4);
            part.local(e + 8, word), part.put(word, *screen.description);
        });
        array(at, 0xB4, 0xB8, 0x18, s.motions, [&](uint32_t m, const Motion& motion) {
            part.put(m, motion.bone), part.put(m + 4, motion.axis), part.put(m + 8, bits(motion.from)), part.put(m + 0xC, bits(motion.to));
            part.put(m + 0x10, bits(motion.speed)), part.put(m + 0x14, bits(motion.acceleration));
        });
        if (s.attachedTo >= 0) part.put(at + 0xE8, 1), part.put(at + 0xEC, uint32_t(s.attachedTo)), part.put(at + 0xF4, 21), part.put(at + 0xF8, 1), part.put(at + 0xFC, 22);
        array(at, 0x50, 0x54, 4, s.stages, [&](uint32_t p, uint32_t i) { part.local(p, stagesAt + i * 0x34); });
        if (s.health > 0) part.put(at + 0x58, 1), part.put(at + 0x5C, bits(s.health));
        part.put(at + 0xE0, 4), part.put(at + 0xE4, ~0u), part.put(at + 0x110, 7), part.put(at + 0x114, 8), part.put(at + 0x118, 9), part.put(at + 0x11C, 5);
        part.put(at + 0x2EC, 0xCAFE);
    }
    void queries(uint32_t at, const std::vector<std::optional<Query>>& list) {
        array(at, 0, 4, 4, list, [&](uint32_t p, const std::optional<Query>& q) { queryAt(p, q); });
    }
    explicit Writer(const Object& o) {
        part.put(0, 1 | 2 << 16), part.put(4, 0xB00B);
        if (o.health > 0) part.put(0xBC, 1), part.put(0xC0, bits(o.health));
        array(0, 0xB4, 0xB8, 0x34, o.stages, [&](uint32_t at, const Stage& s) {
            if (&s == &o.stages[0]) stagesAt = at;
            part.put(at, s.kind), part.put(at + 4, s.limit), part.put(at + 0xC, s.type);
            part.bytes[at + 8] = s.otherType, part.bytes[at + 0x18] = s.keeps;
            part.bytes[at + 0x1A] = !s.parts.empty(), part.bytes[at + 0x24] = !s.groups.empty();
            array(at, 0x1C, 0x20, 1, s.parts, [&](uint32_t p, char v) { part.bytes[p] = v; });
            array(at, 0x28, 0x2C, 1, s.groups, [&](uint32_t p, char v) { part.bytes[p] = v; });
            array(at, 0x10, 0x14, 0x18, s.effects, [&](uint32_t e, const Effect& x) {
                part.put(e, x.kind);
                for (size_t i = 0; i < x.args.size(); ++i) part.put(e + 4 + uint32_t(i) * 4, x.args[i]);
                queries(e + 0x10, x.queries);
            });
        });
        array(0, 8, 0xC, 0x2F0, o.sections, [&](uint32_t at, const Section& s) { section(at, s); });
        array(0, 0x18, 0x1C, 0x14, o.handlers, [&](uint32_t at, const Handler& h) {
            array(at, 4, 8, 0x44, h.commands, [&](uint32_t c, const Command& x) {
                part.put(c, uint32_t(x.section)), part.put(c + 4, x.kind), part.put(c + 8, x.arg), part.put(c + 0xC, x.value);
                for (size_t i = 0; i < x.more.size(); ++i) part.put(c + 0xC + uint32_t(i) * 4, x.more[i]);
                pointTo(c + 0xC, x.pointsTo);
            });
            queries(at + 0xC, h.queries);
        });
        array(0, 0x20, 0x24, 0x24, o.reactions, [&](uint32_t at, const Reaction& r) {
            queries(at + 4, r.queries);
            part.put(at + 0xC, uint32_t(r.section)), part.put(at + 0x10, r.kind), part.put(at + 0x14, uint32_t(r.subject));
            part.put(at + 0x18, r.bit), part.put(at + 0x1C, r.value);
            part.put(at + 0x20, uint32_t(r.once) | r.object << 16);
        });
        array(0, 0x30, 0x34, 0x14, o.queries, [&](uint32_t at, const Query& q) { query(at, q); });
        use(0x84, o.use);
    }
};

struct Loaded {
    GenericSection generic;
    ResolveSection* handlers[16] = {&generic};
    std::vector<char> file;
    SectionRecord record;
    NativeUberObject converted;
    bool valid = true;
    const dtp::UberObjectProp* prop;
    explicit Loaded(const Part& part) : file(build({part})) {
        drm::Plan plan;
        CHECK(drm::decode(file.data(), file.size(), plan));
        CHECK(record.load<storage>(plan, file.data(), handlers, 1, [](uint32_t, ResolveSection&, uint32_t) {}));
        const auto address = reinterpret_cast<uintptr_t>(record.get(0)->base());
        prop = reinterpret_cast<const dtp::UberObjectProp*>(address);
        if (native) valid = convertUberObject(record, address, converted), prop = &converted.prop;
    }
};

struct Host : UberObjectHost {
    std::string log;
    bool script = true;
    int32_t random = 0;
    float length = 0;
    UberObjectState* state = nullptr;
    std::function<void(uint32_t)> onReact, onOutput;
    void add(char c, uint32_t n) { log += (log.empty() ? "" : " ") + std::string(1, c) + std::to_string(n); }
    bool HasScript() override { return script; }
    uint32_t user = 0; // of the last reaction
    void React(uint32_t reaction, uint32_t object, uint32_t by) override { user = by; add('r', reaction + 1000 * object); if (onReact) onReact(reaction); }
    void SendOutput(uint32_t output) override { add('o', output); if (onOutput) onOutput(output); }
    void Broadcast(uint32_t signal) override { add('b', signal); state->Signal(signal); }
    bool Act(uint32_t section, const dtp::UberObjectProp::Action& action) override {
        if (action.kind == 9) return false;
        add('a', section * 1000 + action.kind);
        return true;
    }
    void PlayAnimation(uint32_t section, uint32_t animation) override { add('p', section * 100 + animation); }
    float AnimationLength(uint32_t section, uint32_t animation) override { add('l', section * 100 + animation); return length; }
    int32_t RandomPercent() override { return random; }
    std::vector<uint32_t> hidden = std::vector<uint32_t>(8);
    bool isProtected = false;
    uint32_t HiddenGroups(uint32_t s) override { return hidden[s]; }
    void SetHiddenGroups(uint32_t s, uint32_t groups) override { hidden[s] = groups; }
    bool IsProtected() override { return isProtected; }
    void Report(Missing what, uint32_t kind) override { // once in a row
        const auto before = log;
        add("tcxe"[int(what)], kind);
        const auto last = log.substr(log.rfind(' ') + 1);
        if (before.size() >= last.size() && !before.compare(before.size() - last.size(), last.size(), last)) log = before;
    }
    std::string take() { return std::exchange(log, {}); }
};

struct Run {
    Loaded loaded;
    Host host;
    UberObjectState state;
    explicit Run(const Object& o) : loaded(Writer(o).part), state(*loaded.prop, host) { CHECK(loaded.valid); host.state = &state; }
};
static void inState(Run& run, uint32_t section, int32_t expected, int line) {
    if (run.state.GetState(section) == expected) return;
    std::fprintf(stderr, "line %d: section %u is in state %d\n", line, section, run.state.GetState(section));
    std::abort();
}
#define IS(section, value) inState(run, section, value, __LINE__)
#define LOG(text) do { auto t = run.host.take(); if (t != (text)) { std::fprintf(stderr, "line %d: got %s\n", __LINE__, t.c_str()); std::abort(); } } while (0)

enum : uint32_t { TIME = 1, ALWAYS = 4, QUERY = 11, SIGNAL = 15, LOCAL = 18 };
enum : uint32_t { ANIMATE = 1, WAIT = 2, CHANCE = 8 };
enum : uint32_t { EVENT = 0xC, BROADCAST = 0x10, FLAG = 0x22, REMOVE = 5, PLAIN = 2 };

static Act plain() { return {PLAIN, {}}; }

// Steps that point to what they set, here the groups of parts that are hidden
static uint32_t pointed(const dtp::UberObjectProp::Action& action) {
    if (native) return action.args[0];
    return action.args[0] ? *reinterpret_cast<const uint32_t*>(uintptr_t(action.args[0])) : 0;
}
static void hiddenParts() {
    Object o;
    Section part;
    part.states = {{{}, {{9, {}, 5u}, {9, {}}}, {{9, {}, 6u}}, {{0, true, {9, {}, 7u}}}, {{0, true, {9, {}, 8u}}}}};
    o.sections = {part};
    o.handlers = {{{{0, 6, 9, 0, {}, 10u}, {0, 4, 9}}, {}}};
    Loaded loaded(Writer(o).part);
    CHECK(loaded.valid);
    const auto& state = loaded.prop->sectionList[0].states[0];
    CHECK(pointed(state.enterActions[0]) == 5 && pointed(state.enterActions[1]) == 0 && pointed(state.leaveActions[0]) == 6);
    CHECK(pointed(state.conditionalEnterActions[0].action) == 7 && pointed(state.conditionalLeaveActions[0].action) == 8);
    CHECK(pointed(loaded.prop->handlers[0].commands[0].action) == 10 && loaded.prop->handlers[0].commands[1].arg == 9);

    using cdc::IsGroupHidden;
    CHECK(!IsGroupHidden(0, 1, 1) && IsGroupHidden(1, 1, 7) && !IsGroupHidden(1, 2, 1) && IsGroupHidden(2, 2, 1));
    CHECK(IsGroupHidden(1, 0, 1) && !IsGroupHidden(1, 0, 0)); // without a group the material counts
    CHECK(IsGroupHidden(0x80000000, 32, 0) && !IsGroupHidden(0x80000000, 33, 0) && !IsGroupHidden(0x7FFFFFFF, 0, 0x1234));
    CHECK(IsGroupHidden(~0u, 0, 0x1234) && IsGroupHidden(~0u, 99, 0));
}

// A door: closed (0), open (1), closes after two seconds, and a lock that has to be off
static void door() {
    Object o;
    Section leaf{{{{0}, {{1, {1}}}, {{2, {}}}}, {{1}, {{3, {}}}, {{4, {}}}}}, {{LOCAL, 1, 50, {}, ANIMATE | WAIT, 7}, {TIME, 0, bits(2.f)}}};
    Section lock{{{{0}}, {{}}}, {{LOCAL, 1, 51}}};
    o.sections = {leaf, lock};
    const Query locked{{{1, 1, 0, 0}}}, unlocked{{{1, 1, 1, 0}}};
    o.handlers = {{{{0, 4, 50}}, {unlocked}}, {{{1, 4, 51}, {0, 7, 3}}}, {{{0, 1, 1}}, {std::nullopt}}};
    o.queries = {{{{0, 1, 0, 1}}}, locked};
    o.reactions = {{1, 0, 1}, {2, 0, 1}, {3, 0, 0}, {4, 0, 0, 0, 0, false, 5}, {1, 1, 0}, {1, 0, 0, 0, 0, true}, {2, 0, 0, 0, 0, false, 0, {std::nullopt, locked}}};
    Run run(o);
    run.host.length = 1.f;
    IS(0, -1);
    LOG("");
    CHECK(!run.state.Test(0) && !run.state.Test(1) && !run.state.Test(2));
    run.state.Process(0.25f);
    IS(0, 0), IS(1, 0);
    LOG("a1 r5 r4");
    CHECK(run.state.Test(1));
    run.state.Event(0); // locked
    LOG("");
    run.state.Event(1);
    LOG("o3");
    IS(1, 1);
    run.state.Event(0);
    LOG("a2 p7 l7 r2"); // leaves, then plays the animation
    IS(0, -1);
    CHECK(run.state.GetTransition(0) == 0 && !run.state.Test(0));
    run.state.Event(0); // busy
    run.state.Process(0.5f);
    IS(0, -1);
    run.state.Process(0.5f);
    IS(0, 1);
    LOG("r5003 a3 r0");
    CHECK(run.state.Test(0) && run.state.GetTransition(0) == -1);
    for (int i = 0; i < 8; ++i) run.state.Process(0.25f);
    IS(0, 1);
    LOG("");
    run.state.Process(0.25f); // two seconds have passed
    IS(0, 0);
    LOG("a4 r1 a1"); // the reaction to closing happens only once
    run.state.Event(2); // at once, and a missing query is ignored
    IS(0, 1);
    LOG("a2 a3 r0");
    run.state.Event(3);
    run.state.Event(UINT32_MAX);
    LOG("");
}

static void queries() {
    Object o;
    o.sections = {{{{}, {}}, {}, 1, {0, 1, 1}}, {{{}}, {}}};
    struct Case { Query query; bool expected; };
    const Cond yes{0, 1, 0, 1}, no{0, 1, 0, 0};
    const std::vector<Case> cases{
        {{{yes}}, true}, {{{no}}, false}, {{{yes, no}}, false}, {{{no, yes}, true}, true}, {{{no, no}, true}, false},
        {{{yes}, false, true}, false}, {{{no}, false, true}, true}, {{{yes, no}, true, true}, false},
        {{{}, false}, true}, {{{}, true}, false}, {{{}, false, true}, false}, {{{}, false, true, true}, true}, // empty and missing
        {{{{0, 1, 1, 0}}}, true}, {{{{0, 1, 1, 1}}}, false}, {{{{2, 1, 0, 0}}}, false}, {{{{2, 1, 1, 0}}}, false}, {{{{-1, 1, 1, 0}}}, false},
        {{{{0, 2, 0, 0}}}, false}, {{{{2, 2, 0, 0}}}, true}, {{{{-1, 2, 0, 0}}}, true},
        {{{{0, 3, 1, 0}}}, true}, {{{{0, 3, 0, 0}}}, false}, {{{{0, 3, 0, 1}}}, true}, {{{{0, 3, 2, 1}}}, false}, {{{{5, 3, 0, 1}}}, false},
        {{{{0, 3, 0, 2}}}, true}, {{{{5, 3, 0, 2}}}, false}, {{{{0, 1, 2, 0}}}, true}, {{{no, {0, 8, 0, 0}}, true}, false}, {{{yes, {5, 8, 0, 0}}}, true}, {{}, true}};
    for (auto& c : cases) o.queries.push_back(c.query);
    Run run(o);
    CHECK(run.state.GetFlags(0) == 6 && run.state.NumQueries() == cases.size());
    run.state.Process(0.f);
    for (uint32_t i = 0; i < cases.size(); ++i)
        if (run.state.Test(i) != cases[i].expected) { std::fprintf(stderr, "query %u\n", i); std::abort(); }
    run.state.RemoveSection(0);
    CHECK(!run.state.HasSection(0) && run.state.HasSection(1) && !run.state.HasSection(2) && !run.state.HasSection(-1));
    CHECK(!run.state.Test(0) && !run.state.Test(12) && run.state.Test(17) && !run.state.Test(20) && !run.state.Test(22));
    run.state.RemoveSection(9);
}

static void commands() {
    Object o;
    Section a{{{{0, 1, 2, 3}}, {{4}}, {}}, {{SIGNAL, 1, 5}, {LOCAL, 1, 6}, {0x13, 1, 0}, {SIGNAL, 2, 7, {{0, true}, {3, false}}}, {ALWAYS, 0, 0, {{4, true}}}}};
    Section b{{{{0}}, {}}, {{SIGNAL, 1, 5}}};
    o.sections = {a, b};
    o.handlers = {
        {{{0, 3, 5}}}, {{{0, 4, 6}}}, {{{0, 10, 0x13}}}, {{{0, 2, 1}}}, {{{0, 2, 4}}}, {{{0, 2, 99}}}, // 0 to 5
        {{{0, 1, 0}}}, {{{0, 3, 7}}}, {{{0, 5, 0, 1}}}, {{{0, 5, 3, 1}, {0, 5, 0, 0}}}, // 6 to 9
        {{{0, 1, 77}, {0, 1, uint32_t(-1)}, {7, 1, 0}, {-2, 1, 0}}}, // 10
        {{{0, 8, 1}, {0, 9, 1}, {0, 6, PLAIN}, {0, 6, BROADCAST, 5}, {0, 6, 9}}}, // 11
        {{{0, 5, 4, 1}}}}; // 12
    o.reactions = {{5, 9, 0, 3, 1}, {5, 9, 0, 0, 0}, {5, 0, 1, 0, 1}};
    Run run(o);
    run.state.Event(0); // starts the section first
    IS(0, 1), IS(1, -1);
    auto reset = [&] { run.state.Event(6); IS(0, 0); };
    reset(), run.state.Event(1), IS(0, 1);
    reset(), run.state.Event(2), IS(0, 1);
    reset(), run.state.Event(3), IS(0, 1);
    reset(), run.state.Event(4), IS(0, 0); // the state doesn't have it
    run.state.Event(5), IS(0, 0);
    run.state.Event(7), IS(0, 0); // needs a flag
    run.state.Event(8), run.state.Event(7), IS(0, 2);
    LOG(""); // the player has to use it
    reset(), run.state.Event(9), run.state.Event(7), IS(0, 0);
    LOG("r0 r1");
    run.state.Event(10), IS(0, 0);
    run.state.Process(0.f);
    LOG("");
    run.state.Event(11);
    LOG("c8 c9 a2 b5 x9");
    IS(0, 1), IS(1, 1);
    run.state.Event(12);
    IS(0, 1);
    run.state.Process(0.f);
    IS(0, 0);
}

// Changes while a section changes wait for it
static void nesting() {
    { // actions and reactions that change the state again
        Object o;
        o.sections = {{{{{}, {{EVENT, {0}}, plain()}}, {{}, {{3, {}}}}, {}}, {}}};
        o.handlers = {{{{0, 1, 1}}}, {{{0, 1, 2}}}, {{{0, 1, 0}, {0, 1, 2}}}};
        o.reactions = {{1, 0, 0}, {1, 0, 1}, {1, 0, 2}};
        Run run(o);
        run.state.Process(0.f);
        IS(0, 1);
        LOG("a2 r0 a3 r1");
        run.host.onReact = [&](uint32_t r) { if (r == 0) run.state.Event(1); };
        run.state.Event(2);
        LOG("a2 r0 r2"); // the last request counts, then the command finds it there
        IS(0, 2);
    }
    { // a circle that takes no time stops, and goes on later
        Object o;
        o.sections = {{{{{0}, {plain()}}, {{1}, {{3, {}}}}}, {{ALWAYS, 1}, {ALWAYS, 0}}}};
        Run run(o);
        run.state.Process(0.f);
        const auto first = run.host.take();
        CHECK(first.size() > 6 && first.size() < 500);
        CHECK(run.state.GetState(0) >= 0 && run.state.GetTransition(0) < 0);
        run.state.Process(0.f);
        CHECK(!run.host.take().empty());
    }
    { // the same with a signal to itself in the queue
        Object o;
        o.sections = {{{{{0}, {{EVENT, {0}}}}, {{1}, {{EVENT, {0}}}}}, {{LOCAL, 1, 5}, {LOCAL, 0, 5}}}};
        o.handlers = {{{{0, 4, 5}}}};
        Run run(o);
        run.state.Process(0.f);
        CHECK(run.state.GetTransition(0) >= 0); // stopped on the way
        run.state.Process(0.f);
    }
    { // two sections that push each other
        Object o;
        o.sections = {{{{{}, {{EVENT, {0}}}}, {{}, {{EVENT, {1}}}}}, {}}, {{{{}, {{EVENT, {2}}}}, {{}, {{EVENT, {3}}}}}, {}}};
        o.handlers = {{{{1, 1, 1}}}, {{{1, 1, 0}}}, {{{0, 1, 0}}}, {{{0, 1, 1}}}};
        Run run(o);
        run.state.Process(0.f);
        run.state.Process(0.f);
        CHECK(run.state.GetState(0) >= 0 && run.state.GetState(1) >= 0);
    }
    { // removed by its own action, the later ones still run
        Object o;
        o.sections = {{{{{0}, {{REMOVE, {}}, plain()}}, {}}, {{ALWAYS, 1}}}, {{{}}, {}}};
        o.handlers = {{{{0, 1, 1}, {1, 1, 0}}}};
        Run run(o);
        run.state.Process(0.f);
        LOG("a5 a2");
        CHECK(!run.state.HasSection(0) && run.state.HasSection(1));
        run.state.Event(0), run.state.Signal(1), run.state.Process(1.f);
        LOG("");
    }
}

static void transitions() {
    Object o;
    Section s;
    s.flags = {0, 1};
    s.transitions = {
        {ALWAYS, 1, 0, {}, CHANCE, 0xFFFF, 40},                       // 0
        {QUERY, 2, 0, {}, 0, 0xFFFF, 0, Query{{{0, 3, 5, 0}}}},       // 1
        {QUERY, 0},                                                   // 2, without a query
        {TIME, 3, bits(0.5f), {}, ANIMATE, 4},                        // 3, doesn't wait
        {ALWAYS, -1},                                                 // 4, shipped objects have these
        {0x1D, 0}, {0x1C, 5}, {0x1C, 0}, {0x1D, 0}, {2, 0}, {14, 0}, {0x99, 0}};
    s.states = {{{0}}, {{2, 1}, {plain()}, {}, {{1, true, {3, {}}}, {0, true, {4, {}}}, {0, false, {6, {}}}}, {{1, false, {7, {}}}, {1, true, {8, {}}}}},
        {{3}}, {{4}}, {{5, 6}}, {{7, 8, 9, 10, 11}, {{0x38, {1}}}}};
    o.sections = {s};
    o.handlers = {{{{0, 5, 5, 1}}}, {{{0, 1, 4}}}};
    Run run(o);
    run.host.random = 40;
    run.state.Process(1.f), IS(0, 0);
    run.host.random = 39;
    run.state.Process(1.f), IS(0, 1);
    LOG("a2 a3 a6");
    run.state.Process(1.f), IS(0, 1);
    run.state.Event(0), IS(0, 1);
    run.state.Process(0.f), IS(0, 2);
    LOG("a8");
    run.state.Process(0.499f), run.state.Process(0.f); // retail allows a millisecond
    IS(0, -1);
    CHECK(run.state.GetTransition(0) == 4); // 3 led to state 3 at once, which starts 4 that never ends
    for (int i = 0; i < 3; ++i) run.state.Process(1.f);
    IS(0, -1);
    CHECK(run.state.GetTransition(0) == 4);
    LOG("p4");
    run.state.Event(1);
    IS(0, 5); // no item counts as missing, until a check that isn't implemented
    LOG("a56 t28 t29 t2 t14");
    run.state.Process(0.f);
    LOG("t28 t29 t2 t14");
}

static void signals() {
    Object o;
    Section s{{{{0}}, {}}, {{SIGNAL, 1, 5}}};
    Section sender{{{{0}, {{BROADCAST, {5}}, {FLAG, {1, 3, 1}}, {FLAG, {9, 3, 1}}, {0x37, {8}}}}, {}}, {{SIGNAL, 1, 5}}};
    o.sections = {s, s, sender, s};
    Run run(o);
    run.host.script = false;
    run.state.Signal(5); // none has started
    IS(0, -1);
    run.state.Process(0.f);
    LOG("b5 o8");
    IS(0, 1), IS(1, 1), IS(2, 1), IS(3, 0); // for the sender itself it waits, and the last hadn't started
    CHECK(run.state.GetFlags(1) == 8);
    run.state.Signal(4), IS(3, 0);
    run.state.Signal(5), IS(3, 1), IS(2, 1);
    LOG("");
}

// A menu sends its choice to an object by name
static void messages() {
    Object o;
    Section s{{{{0, 1}}, {}, {}}, {{0x2E, 1, 0, {}, 0, 0xFFFF, 0, {}, "first"}, {0x2E, 2, 0, {}, 0, 0xFFFF, 0, {}, "second"}}};
    o.sections = {s};
    Run run(o);
    run.state.Message("second"), IS(0, -1); // it has not started
    run.state.Process(0.f), IS(0, 0);
    run.state.Message("third"), IS(0, 0);
    run.state.Signal(0), IS(0, 0);
    run.state.Message("second"), IS(0, 2);
    run.state.Message("first"), IS(0, 2); // the state has no transitions
    LOG("");
}

// A door that the player opens and a panel that only works while a flag is set
static void uses() {
    constexpr uint32_t USE = 0x13;
    Object o;
    Section leaf{{{{0, 1}}, {{2}}}, {{TIME, 0, bits(100.f)}, {USE, 1, 8, {}, ANIMATE | WAIT, 2}, {USE, 0, 10, {}, ANIMATE, 3}}};
    Section panel{{{{0, 1}}, {}}, {{USE, 1, 14, {{0, true}}}, {USE, 1, 8, {{1, true}}}}};
    panel.use = {4, 1.5f};
    Section other{{{}}, {}};
    other.use = {6};
    o.sections = {leaf, panel, other};
    o.use = {4, 2.f, 2, true, {5}};
    o.handlers = {{{{1, 5, 1, 1}}}};
    o.reactions = {{3, 0, 1}, {4, 0, 1}, {5, 0, 1, 1, 1}, {1, 1, 0}};
    Run run(o);
    auto& s = run.state;
    CHECK(s.FindUse(0) == -1); // hasn't started
    s.Process(0.f);
    LOG("r3");
    CHECK(run.host.user == ~0u);
    CHECK(s.GetUse(0) == &run.loaded.prop->use && s.GetUse(1)->range == 1.5f && !s.GetUse(2) && !s.GetUse(3));
    CHECK(s.FindUse(0) == 1 && s.FindUse(1) == -1 && s.FindUse(2) == -1 && s.FindUse(3) == -1);
    CHECK(run.loaded.prop->sectionList[0].transitions[1].input == 8);
    s.Use(0, 0, 5), s.Use(0, 2, 5), s.Use(0, -1, 5), s.Use(1, 0, 5), s.Use(7, 0, 5); // not offered
    IS(0, 0), IS(1, 0);
    LOG("");
    run.host.length = 1.f;
    s.Use(0, 1, 42);
    LOG("p2 l2 r0");
    CHECK(run.host.user == 42 && s.FindUse(0) == -1); // busy
    s.Use(0, 1, 43);
    LOG("");
    s.Process(1.f);
    LOG("r1");
    CHECK(run.host.user == 42);
    IS(0, 1);
    CHECK(s.FindUse(0) == 2);
    s.Use(0, 2, 43);
    LOG("p3"); // doesn't wait for it
    IS(0, 0);
    s.Event(0);
    LOG("r2");
    CHECK(run.host.user == ~0u && s.FindUse(1) == 1); // of the section with the flag
    s.RemoveSection(1);
    CHECK(s.FindUse(1) == -1 && !s.GetUse(1));
}

static void rays() {
    using namespace cdc;
    const Vector min{-1, -2, 0}, max{1, 2, 3};
    float d = -1;
    // Turned by 90 degrees around Z, twice as large along its X, at (10, 20, 30)
    const Matrix m{{{0, 2, 0, 0}, {-1, 0, 0, 0}, {0, 0, 1, 0}, {10, 20, 30, 1}}};
    CHECK(RayHitsBox({0, 20, 31}, {1, 0, 0}, m, min, max, d) && d == 8);
    CHECK(RayHitsBox({10, 10, 31}, {0, 1, 0}, m, min, max, d) && d == 8);
    CHECK(RayHitsBox({10, 20, 40}, {0, 0, -1}, m, min, max, d) && d == 7);
    CHECK(RayHitsBox({11, 21, 32}, {0, 0, -1}, m, min, max, d) && d == 0); // inside
    CHECK(!RayHitsBox({0, 20, 31}, {-1, 0, 0}, m, min, max, d)); // behind
    CHECK(!RayHitsBox({0, 23, 31}, {1, 0, 0}, m, min, max, d) && RayHitsBox({0, 21.9f, 31}, {1, 0, 0}, m, min, max, d));
    CHECK(!RayHitsBox({0, 20, 34}, {1, 0, 0}, m, min, max, d) && !RayHitsBox({0, 0, 31}, {.6f, .8f, 0}, m, {0, 0, 0}, {0, 0, 0}, d));
    CHECK(!RayHitsBox({0, 20, 31}, {1, 0, 0}, m, max, min, d) && !RayHitsBox({0, 20, 31}, {1, 0, 0}, Matrix{}, min, max, d));
    const Vector ahead{0, -1, 0}; // the box's X points to +Y
    CHECK(FacesSide(ahead, m, 0) && !FacesSide(ahead, m, 1) && !FacesSide(ahead, m, 2) && !FacesSide(ahead, m, 3) && FacesSide(ahead, m, 9));
    CHECK(FacesSide({0, 1, 0}, m, 3) && FacesSide({1, 0, 0}, m, 1) && FacesSide({-1, 0, 0}, m, 4) && FacesSide({0, 0, 1}, m, 5) && FacesSide({0, 0, -1}, m, 2));
}

static void malformed() {
    Object o;
    o.sections = {{{{{0, 1}, {plain()}, {plain()}, {{0, true, plain()}}, {{0, true, plain()}}}}, {{QUERY, 0, 0, {{0, true}}, 0, 0xFFFF, 0, Query{{{0, 1, 0, 0}}}}, {TIME, 0}}, 0, {1, 1, 1}}, {}};
    o.handlers = {{{{0, 1, 0}}, {Query{{{0, 1, 0, 0}}}}}};
    o.reactions = {{1, 0, 0, 0, 0, false, 0, {Query{{{0, 1, 0, 0}}}}}};
    o.queries = {{{{0, 1, 0, 0}}}};
    o.use = {4, 2.f, 3, true, {5, 7}};
    o.sections[0].use = {6, 1.f};
    o.sections[0].motions = {{0, 2, 0.f, 1.f, 1.f, 0.f}};
    o.health = 7.f;
    o.stages = {{1, 0, {{5, {0}, {Query{{{0, 1, 0, 0}}}}}}, true, 0, false, {1, 2}, {3, 4}}};
    o.sections[0].stages = {0};
    const Part good = Writer(o).part;
    {
        Loaded l(good);
        CHECK(l.valid);
        auto& p = *l.prop;
        CHECK(p.family == 2 && p.id == 0xB00B && p.numSections == 2 && p.sectionList[0].modelIndex == 3);
        CHECK(p.sectionList[0].states[0].transitions[1] == &p.sectionList[0].transitions[1]);
        CHECK(!p.sectionList[1].states && p.reactions[0].queries[0]->conditions[0].kind == 1);
        CHECK(p.sectionList[0].hasOwnHighlight == 0xFE && p.sectionList[0].isHighlighted == 0xCA);
        CHECK(p.use.kind == 4 && p.use.range == 2.f && p.use.axis == 3 && p.use.needsFacing && p.use.numPlayerActions == 2 && p.use.playerActions[1] == 7);
        const auto& all = p.GetBreaking();
        CHECK(all.flags == 1 && all.health == 7.f && all.numStages == 1 && p.sectionList[0].breakStages[0] == all.stages);
        CHECK(all.stages->keeps && all.stages->parts[1] == 2 && all.stages->groups[0] == 3 && all.stages->effects->queries[0]->conditions[0].kind == 1);
        CHECK(p.sectionList[0].use.kind == 6 && !p.sectionList[1].use.kind && !p.sectionList[1].use.playerActions);
    }
    if (!native) return; // the 32-bit engine uses the data as it is
    auto refuse = [&](const Part& p) { CHECK(!Loaded(p).valid); };
    const auto& links = good.fixups[0];
    const auto target = [&](uint32_t site) {
        for (size_t i = 0; i < links.size(); i += 2) if (links[i] == site) return links[i + 1];
        std::abort();
    };
    const uint32_t sections = target(0xC), stages = target(0xB8);
    { Part p = good; for (size_t i = 0; i < links.size(); i += 2) if (links[i] == target(sections + 0x54)) p.fixups[0][i + 1] += 4; refuse(p); } // between two stages
    for (size_t i = 0; i < links.size(); i += 2) { // each pointer
        Part p = good;
        p.fixups[0][i + 1] = uint32_t(good.bytes.size()) - 1; // too short for the flags and player actions, unaligned for the others
        refuse(p);
        p = good;
        p.fixups[0].erase(p.fixups[0].begin() + i, p.fixups[0].begin() + i + 2);
        p.put(links[i], 0x1234); // not a pointer
        refuse(p);
    }
    for (uint32_t at : {8u, 0x18u, 0x20u, 0x30u, 0x84u + 0x24, 0xB4u, sections + 0xC, sections + 0x14, sections + 0x20, sections + 0x4C, sections + 0x50, sections + 0xB4, sections + 0x120 + 0x24, stages + 0x10, stages + 0x1C, stages + 0x28})
        for (uint32_t count : {0x10000u, 0x20000000u, UINT32_MAX}) { Part p = good; p.put(at, count); refuse(p); }
    Part cut = good;
    cut.bytes.resize(0x34);
    for (auto& f : cut.fixups) f.clear();
    refuse(cut);
}

static float ride(SectionMotion& motion, const MotionPath& path, float step, float& fastest) {
    float time = 0.f, before = motion.Offset(path);
    fastest = 0.f;
    for (bool arrives = false; !arrives;) {
        arrives = motion.Update(path, step);
        time += step;
        const float now = motion.Offset(path);
        CHECK(now >= std::min(path.from, path.to) && now <= std::max(path.from, path.to) && time < 100.f);
        fastest = std::max(fastest, std::fabs(now - before) / step);
        before = now;
    }
    CHECK(!motion.IsMoving() && !motion.Update(path, step));
    return time;
}

// Parts that move, for example the cabin of an elevator
static void motions() {
    Object o;
    o.sections = {{}, {}};
    o.sections[0].motions = {{0, 2, 0.f, 100.f, 20.f, 10.f}, {3, 1, 5.f, -5.f, 2.f, 0.f}};
    o.sections[1].attachedTo = 0;
    Loaded l(Writer(o).part);
    CHECK(l.valid);
    auto& section = l.prop->sectionList[0];
    CHECK(section.numMotions == 2 && section.motions[1].bone == 3 && section.motions[1].axis == 1 && !section.isAttached);
    CHECK(l.prop->sectionList[1].isAttached && !l.prop->sectionList[1].attachedTo && !l.prop->sectionList[1].numMotions);
    auto& held = l.prop->sectionList[1];
    using Prop = dtp::UberObjectProp::SectionProp;
    CHECK(held.hostPointKind == Prop::AtMarker && held.hostPoint == 21 && held.ownPointKind == Prop::AtSegment && held.ownPoint == 22);
    CHECK(SECTION_IsAttached(held, 1, 2) && !SECTION_IsAttached(section, 0, 2) && !SECTION_IsAttached(held, 0, 2) && !SECTION_IsAttached(held, 1, 0));
    held.hostPointKind = 2;
    CHECK(!SECTION_IsAttached(held, 1, 2));

    CHECK(section.cameraBone == 7 && section.fovBone == 8 && section.fovOriginBone == 9 && section.lookAtMarker == 5);
    CHECK(section.arrivalMarker == 4 && section.occupiedMarker == -1);

    auto lift = MotionPath::Make(section, 0, 0, nullptr);
    CHECK(lift.from == 0.f && lift.to == 100.f && lift.speed == 20.f && lift.acceleration == 10.f && lift.deceleration == 10.f);
    float fastest;
    for (float step : {0.001f, 1 / 60.f, 0.1f}) { // 2 s to speed up, 3 s at full speed, 2 s to slow down
        SectionMotion motion;
        CHECK(motion.Offset(lift) == 0.f && !motion.IsMoving() && !motion.Update(lift, step));
        motion.Set(SectionMotion::ToEnd);
        CHECK(motion.IsMoving() && !motion.Update(lift, 0.f) && motion.Offset(lift) == 0.f); // paused
        CHECK(std::fabs(ride(motion, lift, step, fastest) - 7.f) < 0.3f && std::fabs(fastest - 20.f) < 0.5f);
        CHECK(motion.mode == SectionMotion::AtEnd && motion.Offset(lift) == 100.f);
        motion.Set(SectionMotion::ToStart);
        CHECK(motion.Offset(lift) == 100.f);
        CHECK(std::fabs(ride(motion, lift, step, fastest) - 7.f) < 0.3f && motion.mode == SectionMotion::AtStart && motion.Offset(lift) == 0.f);
    }
    lift.to = 40.f; // too short for the full speed, 2 s each to the middle and to the end
    lift.speed = 50.f;
    SectionMotion motion;
    motion.Set(SectionMotion::ToEnd);
    CHECK(std::fabs(ride(motion, lift, 0.01f, fastest) - 4.f) < 0.2f && std::fabs(fastest - 20.f) < 0.5f);

    const auto down = MotionPath::Make(section, 0, 1, nullptr); // at once at full speed
    motion.Set(SectionMotion::ToEnd);
    CHECK(motion.Offset(down) == 5.f && !motion.Update(down, 1.f) && motion.Offset(down) == 3.f);
    motion.Set(7); // unknown
    CHECK(motion.Offset(down) == 3.f && motion.Update(down, 100.f) && motion.Offset(down) == -5.f);
    motion.Set(SectionMotion::ToStart);
    CHECK(!motion.Update(down, 1.f) && motion.Offset(down) == -3.f);
    motion.Set(SectionMotion::AtStart);
    CHECK(motion.Offset(down) == 5.f);

    lift.speed = 0.f; // would never arrive
    motion.Set(SectionMotion::ToEnd);
    CHECK(motion.Update(lift, 0.1f) && motion.mode == SectionMotion::AtEnd);

    // What the level changes
    dtp::UberObjectMotionChange changes[] = {{1, 0, 1.f, 2.f, 1, 3.f, 1, 4.f}, {0, 0, 10.f, 200.f, 1, 5.f, 0, 6.f}, {0, 1, 7.f, 8.f, 0, 9.f, 1, 11.f}};
    dtp::IntroDataUberObject extra {};
    extra.type = 0x11;
    extra.numMotions = 3;
    extra.motions = changes;
    lift = MotionPath::Make(section, 0, 0, &extra);
    CHECK(lift.from == 10.f && lift.to == 200.f && lift.speed == 5.f && lift.acceleration == 10.f);
    lift = MotionPath::Make(section, 0, 1, &extra);
    CHECK(lift.from == 7.f && lift.to == 8.f && lift.speed == 2.f && lift.acceleration == 11.f && lift.deceleration == 11.f);
    extra.type = 0; // without this part
    CHECK(MotionPath::Make(section, 0, 0, &extra).to == 100.f);
}

static bool close(const cdc::Matrix& a, const cdc::Matrix& b) {
    for (int i = 0; i < 16; ++i) if (std::fabs(a.m[i / 4][i % 4] - b.m[i / 4][i % 4]) > 0.001f) return false;
    return true;
}

// Sections that are held by others, such as the buttons in a cabin
static void attached() {
    using Prop = dtp::UberObjectProp::SectionProp;
    HMarker markers[2] {};
    markers[0].number = 1, markers[0].id = 9; // other than its number
    markers[1].segment = 1, markers[1].number = 2, markers[1].id = 1;
    const float at[] {10.f, 20.f, 30.f};
    std::copy(at, at + 3, markers[1].position);
    markers[1].rotation[2] = 1.5707963f;
    HInfo info {};
    info.numMarkers = 2, info.markers = markers;
    Segment segments[2] {};
    segments[0].parent = ~0u, segments[0].pivot.x = 1000.f, segments[0].hInfo = &info;
    segments[1].pivot.y = 100.f;
    auto model = std::make_unique<dtp::Model>();
    std::memset(static_cast<void*>(model.get()), 0, sizeof(dtp::Model));
    model->oldNumSegments = 2, model->oldSegmentList = segments;

    // The marker is listed at the first segment, which is where its place counts from
    const auto point = SECTION_Point(model.get(), Prop::AtMarker, 1, nullptr);
    CHECK(std::fabs(point.m[3][0] - 10.f) < 0.001f && std::fabs(point.m[3][1] - 20.f) < 0.001f && std::fabs(point.m[3][2] - 30.f) < 0.001f);
    CHECK(std::fabs(point.m[0][1] - 1.f) < 0.001f);
    CHECK(SECTION_Point(model.get(), Prop::AtSegment, 1, nullptr).m[3][1] == 100.f);
    CHECK(close(SECTION_Point(model.get(), Prop::AtMarker, 77, nullptr), cdc::identity4x4)); // no such marker or segment
    CHECK(close(SECTION_Point(model.get(), Prop::AtSegment, 5, nullptr), cdc::identity4x4));
    CHECK(close(SECTION_Point(nullptr, Prop::AtMarker, 1, nullptr), cdc::identity4x4));

    CHECK(SECTION_PointSegment(model.get(), Prop::AtSegment, 1) == 1 && SECTION_PointSegment(model.get(), Prop::AtSegment, 5) == 0);
    CHECK(SECTION_PointSegment(model.get(), Prop::AtMarker, 1) == 0 && SECTION_PointSegment(nullptr, Prop::AtSegment, 1) == 0);

    // Any rotation comes back from its matrix
    for (float x : {-3.f, -1.f, 0.f, 1.57f, 2.5f}) for (float y : {-1.5707963f, -1.2f, 0.f, 0.7f, 1.5707963f}) for (float z : {-3.14f, 0.f, 0.4f, 2.f}) {
        cdc::Euler angles {};
        angles.x = x, angles.y = y, angles.z = z;
        const auto place = SECTION_Place({1.f, -2.f, 3.f, 0.f}, angles);
        CHECK(close(place, SECTION_Place({1.f, -2.f, 3.f, 0.f}, SECTION_Angles(place))));
        CHECK(close(place * SECTION_Inverse(place), cdc::identity4x4) && close(SECTION_Inverse(place) * place, cdc::identity4x4));
    }

    // The object is turned around. What is attached follows, and its own point lies on the other
    cdc::Euler half {};
    half.z = 3.1415927f;
    auto cabin = SECTION_Place({500.f, 600.f, 700.f, 0.f}, half);
    const cdc::Matrix pose[2] {cabin, cabin};
    CHECK(close(SECTION_Point(model.get(), Prop::AtMarker, 1, pose), cabin * point));
    auto part = cabin * point;
    CHECK(std::fabs(part.m[3][0] - 490.f) < 0.01f && std::fabs(part.m[3][1] - 580.f) < 0.01f && std::fabs(part.m[3][2] - 730.f) < 0.01f);
    CHECK(close(cabin * point * SECTION_Inverse(point), cabin)); // the same point on both: nothing moves

    // A lift takes the points of the object along, but only as many segments as there are
    cdc::Matrix object[3] {cdc::identity4x4, cdc::identity4x4, cdc::identity4x4};
    SECTION_Carry(pose, 2, object, 1);
    CHECK(close(object[0], cabin) && close(object[1], cdc::identity4x4));
    SECTION_Carry(pose, 2, object, 3);
    CHECK(close(SECTION_Point(model.get(), Prop::AtMarker, 1, object), cabin * point) && close(object[2], cdc::identity4x4));
    SECTION_Carry(nullptr, 2, object, 3);
    SECTION_Carry(pose, 2, nullptr, 3);
    CHECK(close(object[0], cabin));
    SECTION_Shift(part, 0, 5.f); // along its own x, which is -y here
    CHECK(std::fabs(part.m[3][0] - 490.f) < 0.01f && std::fabs(part.m[3][1] - 575.f) < 0.01f);
}

// What happens on the screen of an object goes to the states that wait for it
static void screens() {
    constexpr uint32_t CLOSED = UberObjectState::ScreenClosed, VALID = UberObjectState::CodeValid;
    CHECK(CLOSED == 0x14 && VALID == 0x15 && UberObjectState::StartHacking == 0x1A);
    Object o;
    Section keypad{{{{0}}, {{1, 2}, {{0x25, {0}}}, {{0x25, {UINT32_MAX}}}}, {}}, {{0x13, 1}, {VALID, 2}, {CLOSED, 0}}};
    keypad.screens = {{1, 0, 77}, {0, 5, {}}};
    o.sections = {keypad};
    Run run(o);
    auto& info = run.loaded.prop->sectionList[0];
    CHECK(info.numScreens == 2 && info.screens[0].kind == 1 && *info.screens[0].description == 77);
    CHECK(info.screens[1].kind == 0 && info.screens[1].index == 5 && !info.screens[1].description);
    auto& s = run.state;
    s.SendTrigger(0, CLOSED); // it has not started
    s.Process(0.f), IS(0, 0);
    s.SendTrigger(0, VALID), IS(0, 0); // nobody uses it
    s.Use(0, 0, 1), IS(0, 1);
    LOG("a37");
    s.SendTrigger(1, CLOSED), IS(0, 1); // there is no such section
    s.SendTrigger(0, CLOSED), IS(0, 0);
    LOG("a37");
    s.Use(0, 0, 1), s.SendTrigger(0, VALID), IS(0, 2);
    run.host.take();

    CHECK(!SCREEN_Get());
    SCREEN_Open({5, 1, 9, "keypad", "0451"});
    const ObjectScreen *screen = SCREEN_Get();
    CHECK(screen && screen->object == 5 && screen->movie == 9 && screen->file == "keypad");
    CHECK(SCREEN_Accepts(*screen, "0451") && !SCREEN_Accepts(*screen, "451") && !SCREEN_Accepts(*screen, "04510") && !SCREEN_Accepts(*screen, ""));
    CHECK(!SCREEN_Accepts({5, 1, 9, "keypad", ""}, "")); // no code opens it
    SCREEN_Close(5, 0), SCREEN_Close(4, 1), SCREEN_CloseAll(4);
    CHECK(SCREEN_Get());
    SCREEN_Close(5, 1);
    CHECK(!SCREEN_Get());
    SCREEN_Open({5, 1, 9, "keypad", "1"}), SCREEN_Open({6, 0, 9, "keypad", "2"}); // instead of the other
    SCREEN_CloseAll(5);
    CHECK(SCREEN_Get() && SCREEN_Get()->object == 6);
    SCREEN_CloseAll(6);
    CHECK(!SCREEN_Get());
    CHECK(SCREEN_GetKind("scaleform\\inworld\\keypads\\keypad\\keypad") == ObjectScreen::Keypad);
    CHECK(SCREEN_GetKind("scaleform\\inworld\\keypad") == ObjectScreen::None && SCREEN_GetKind(nullptr) == ObjectScreen::None);
}

// A computer: it starts up, asks for the password and shows the mails, each as another screen of one section
static void computers() {
    const char *login = "scaleform\\inworld\\computers\\authentication\\computerauthentication", *os = "scaleform\\inworld\\computers\\os\\os";
    const char *mailbox = "scaleform\\inworld\\computers\\mailbox\\computermailbox", *hacking = "scaleform\\inworld\\computers\\hacking\\computerhacking";
    const char *hub = "scaleform\\inworld\\computers\\securityhub\\securityhub", *keypad = "scaleform\\inworld\\keypads\\keypad\\keypad";
    CHECK(SCREEN_GetKind(login) == ObjectScreen::Login && SCREEN_GetKind(os) == ObjectScreen::StartUp);
    CHECK(SCREEN_GetKind(mailbox) == ObjectScreen::Mailbox && SCREEN_GetKind(hacking) == ObjectScreen::None);
    CHECK(SCREEN_ClosedTrigger(ObjectScreen::Login) == UberObjectState::ScreenClosed && SCREEN_ClosedTrigger(ObjectScreen::Mailbox) == UberObjectState::ScreenClosed);
    CHECK(SCREEN_AreEnough({hacking, login, os, mailbox}) && SCREEN_AreEnough({keypad, hacking, nullptr}));
    CHECK(!SCREEN_AreEnough({login, os, hub, hacking}) && !SCREEN_AreEnough({hacking}) && !SCREEN_AreEnough({nullptr}) && !SCREEN_AreEnough({}));

    ObjectScreen screen {1, 0, 2, "computer", "neuralhub", ObjectScreen::Login};
    CHECK(screen.IsComputer() && screen.IsOnDevice() && SCREEN_Accepts(screen, "neuralhub") && !screen.canBeHacked && screen.mails.empty());
    screen.kind = ObjectScreen::EBook;
    CHECK(!screen.IsComputer() && !screen.IsOnDevice());
    screen.kind = ObjectScreen::Keypad;
    CHECK(!screen.IsComputer() && screen.IsOnDevice());

    CHECK(!SCREEN_WasRead(5) && SCREEN_MarkRead(5) && !SCREEN_MarkRead(5) && SCREEN_WasRead(5) && !SCREEN_WasRead(6));
    SCREEN_ForgetMails();
    CHECK(!SCREEN_WasRead(5));

    constexpr uint32_t CLOSED = UberObjectState::ScreenClosed, VALID = UberObjectState::CodeValid;
    Object o;
    Section computer{{{{0}, {{0x25, {UINT32_MAX}}}}, {{1, 2}, {{0x25, {1}}}}, {{3}, {{0x25, {3}}}}}, {{0x13, 1}, {VALID, 2}, {CLOSED, 0}, {CLOSED, 0}}};
    o.sections = {computer};
    Run run(o);
    auto& s = run.state;
    s.Process(0.f), run.host.take();
    s.Use(0, 0, 1), IS(0, 1);
    LOG("a37");
    s.SendTrigger(0, VALID), IS(0, 2);
    LOG("a37");
    s.SendTrigger(0, CLOSED), IS(0, 0);
    LOG("a37");
}

static void newspapers() {
    constexpr uint32_t READ = UberObjectState::ReaderClosed;
    CHECK(SCREEN_ClosedTrigger(ObjectScreen::Newspaper) == READ && SCREEN_ClosedTrigger(ObjectScreen::EBook) == READ && SCREEN_ClosedTrigger(ObjectScreen::Keypad) == UberObjectState::ScreenClosed);
    CHECK(SCREEN_GetKind("scaleform\\inworld\\readables\\ireader\\ireader") == ObjectScreen::EBook);
    Object o;
    Section reader{{{{0}}, {{1}, {{0x26, {0, 1}}}, {{0x27, {0}}}}}, {{0x13, 1}, {READ, 0}}};
    o.sections = {reader};
    Run run(o);
    auto& s = run.state;
    s.Process(0.f), s.Use(0, 0, 1), IS(0, 1);
    LOG("a38");
    s.SendTrigger(0, UberObjectState::ScreenClosed), IS(0, 1); // would leave the player in it
    s.SendTrigger(0, READ), IS(0, 0);
    LOG("a39");

    // An e-book. Graphs tell the first reading from later ones by the number of the reaction, also while it is open
    Object book;
    Section pages{{{{0}}, {{1}, {{0x26, {0}}}}, {{2}, {{0x27, {0}}}}, {{3}, {{0x26, {0}}}}}, {{0x13, 1}, {READ, 2}, {0x13, 3}, {READ, 2}}};
    book.sections = {pages};
    book.reactions = {{1, 0, 1}, {1, 0, 3}};
    Run reading(book);
    auto& b = reading.state;
    b.Process(0.f), b.Use(0, 0, 1);
    CHECK(reading.host.take() == "a38 r0");
    for (int i = 0; i < 2; ++i) {
        b.SendTrigger(0, READ);
        CHECK(reading.host.take() == "a39");
        b.Use(0, 2, 1);
        CHECK(reading.host.take() == "a38 r1");
    }

    dtp::NewsImage images[] = {{"first", 71}, {"", 72}, {nullptr, 73}, {"none", 0}, {"last", 74}};
    dtp::NewsMainArticle main[2] {};
    main[0].hasCondition = 1, main[0].stridx_headline = 1;
    main[1].stridx_headline = 2, main[1].stridx_text = 3, main[1].numImages = 5, main[1].images = images;
    dtp::NewsArticle secondary[1] {};
    secondary[0].stridx_headline = 4, secondary[0].stridx_text = 5;
    dtp::Newspaper paper {};
    paper.stridx_name = 6;
    paper.numMainArticles = 2, paper.mainArticles = main;
    paper.numSecondaryArticles = 1, paper.secondaryArticles = secondary;
    paper.numAds = 1, paper.ads = images;
    NewsPage page;
    CHECK(SCREEN_ChooseNews(paper, page));
    CHECK(page.name == 6 && page.headline == 2 && page.text == 3 && page.secondHeadline == 4 && page.secondText == 5);
    CHECK(page.pictures.size() == 2 && page.pictures[0].name == "first" && page.pictures[1].texture == 74 && page.ads.size() == 1);
    paper.numMainArticles = 1; // only the one with a condition
    CHECK(!SCREEN_ChooseNews(paper, page));
    paper.numMainArticles = 2, paper.numSecondaryArticles = 0;
    CHECK(!SCREEN_ChooseNews(paper, page));
}

// The states come back without telling anybody
static void checkpoints() {
    Object o;
    Section leaf{{{{0}, {{1, {1}}}, {{2, {}}}}, {{}, {{1, {3}}, {0x3D, {}}, {EVENT, {0}}}, {}, {{0, true, {2, {}}}, {1, true, {3, {}}}}}}, {{LOCAL, 1, 50, {}, ANIMATE | WAIT, 7}}};
    leaf.flags = {0, 0};
    Section gone{{{{}, {}}}, {}};
    o.sections = {leaf, gone};
    o.handlers = {{}, {{{0, 4, 50}, {0, 6, 0, 1}}}};
    o.reactions = {{0, 0, 1}, {1, 0, 0, 0, 0, true}};
    Run run(o);
    run.host.length = 1.f;
    run.state.Process(.1f);
    const auto closed = run.state.Save();
    run.state.Event(1);
    run.state.Process(.25f);
    const auto opening = run.state.Save();
    run.state.Process(1.f);
    IS(0, 1);
    run.state.RemoveSection(1);
    const auto open = run.state.Save();
    run.host.take();

    Run fresh(o); // the first update has not come yet
    fresh.host.length = 1.f;
    fresh.state.Restore(open);
    CHECK(fresh.state.GetState(0) == 1 && !fresh.state.HasSection(1) && fresh.state.GetFlags(0) == run.state.GetFlags(0));
    const auto shown = fresh.host.take();
    CHECK(shown.find("p7") != std::string::npos && shown.find("a1") != std::string::npos && shown.find("a61") != std::string::npos && shown.find("a1005") != std::string::npos);
    CHECK(shown.find('r') == std::string::npos && shown.find('o') == std::string::npos);
    fresh.state.Process(.1f);
    CHECK(fresh.host.take().empty() && fresh.state.GetState(0) == 1);

    Run between(o); // goes on with the rest of the transition
    between.state.Restore(opening);
    CHECK(between.state.GetState(0) == -1 && between.state.GetTransition(0) == 0 && between.host.take() == "p7");
    between.state.Process(.25f);
    CHECK(between.state.GetState(0) == -1);
    between.state.Process(.6f);
    CHECK(between.state.GetState(0) == 1);

    Run other(o);
    other.state.Restore({}); // of something else
    CHECK(other.state.GetState(0) == -1 && other.state.HasSection(1));
    other.state.Restore(closed);
    CHECK(other.state.GetState(0) == 0 && other.host.take() == "a1");
}

// What the level sends to an object as it starts, here to lock the button of an elevator
static void startEvents() {
    Object o;
    Section button{{{{0}}, {}, {{1}}}, {{0x13, 1}, {LOCAL, 0, 5}}};
    o.sections = {button};
    o.handlers = {{{{0, 1, 2}}}, {{{0, 4, 5}}}}; // lock, unlock
    const uint32_t lock[] = {0, 77}; // there is no such event
    Run run(o);
    run.state.SendStartEvents(lock, 2);
    run.state.Process(.1f), IS(0, 2);
    CHECK(run.state.FindUse(0) == -1);
    run.state.Event(1), IS(0, 0);
    run.state.SendStartEvents(lock, 2), IS(0, 0); // only once
    CHECK(run.state.GetState(0) == 0);

    Run restored(o); // also after a checkpoint
    restored.state.Restore(run.state.Save());
    restored.state.SendStartEvents(lock, 2);
    CHECK(restored.state.GetState(0) == 0);

    Run open(o);
    open.state.SendStartEvents(nullptr, 0);
    open.state.Process(.1f), IS(0, 0);
}

// Somebody left while both leaves of a door were opening, so its script closes it as soon as the
// first one is open. The second one ends in the same update and has to hear that too.
static void leaves() {
    Object o;
    Section leaf{{{{0}, {}}, {{1}, {}}}, {{LOCAL, 1, 1, {}, ANIMATE | WAIT, 7}, {LOCAL, 0, 2, {}, ANIMATE | WAIT, 8}}};
    o.sections = {leaf, leaf};
    o.handlers = {{{{0, 4, 1}, {1, 4, 1}}}, {{{0, 4, 2}, {1, 4, 2}}}};
    for (int32_t first : {0, 1}) {
        o.reactions = {{1, first, 1}};
        Run run(o);
        run.host.length = 1.f;
        run.host.onReact = [&](uint32_t) { run.state.Event(1); };
        run.state.Process(0.f), IS(0, 0), IS(1, 0);
        run.state.Event(0);
        run.state.Process(.5f);
        run.state.Event(1); // too early, both ignore it
        CHECK(run.state.GetTransition(0) == 0 && run.state.GetTransition(1) == 0);
        run.host.take();
        run.state.Process(.5f);
        CHECK(run.state.GetTransition(0) == 1 && run.state.GetTransition(1) == 1);
        run.state.Process(.5f), IS(0, -1), IS(1, -1); // the whole animation plays
        run.state.Process(.5f), IS(0, 0), IS(1, 0);
    }
}

// Health, and what happens when it is gone
// Numbers that steps point to or take from the object
static void settings() {
    constexpr uint32_t mark = 0x5EAF00D5;
    Object o;
    o.sections = {{{{{}, {{0x36, {0, mark, 7, 0xFFFF}}}, {}}}}};
    Part part = Writer(o).part;
    uint32_t site = 0, word;
    while (std::memcpy(&word, &part.bytes[site], 4), word != mark) site += 4;
    const auto values = uint32_t(part.bytes.size()), list = values + 8;
    part.bytes.resize(list + 16);
    part.put(values, bits(.5f)), part.put(values + 4, bits(.25f));
    part.local(site, values);
    part.put(0x74, 2), part.local(0x78, list), part.local(list + 12, values + 4); // the first has none
    Loaded l(part);
    CHECK(l.valid && l.prop->numSettings == 2 && !l.prop->settings[0].value && *l.prop->settings[1].value == bits(.25f));
    const auto& action = l.prop->sectionList[0].states[0].enterActions[0];
    CHECK(action.kind == 0x36 && action.args[0] == 0 && action.args[2] == 7);
    if (!native) return;
    CHECK(action.args[1] == bits(.5f));
    part.put(0x74, 99);
    CHECK(!Loaded(part).valid);
}

static void looks() {
    using Change = dtp::UberObjectProp::LookChange;
    static_assert(sizeof(Change) == 0x38 && offsetof(Change, hasTexture) == 0x1C && offsetof(Change, materialGroup) == 0x30);
    Object o;
    o.sections = {{}};
    Part part = Writer(o).part;
    const auto list = uint32_t(part.bytes.size()), changes = list + 16;
    part.bytes.resize(changes + 2 * 0x38);
    part.local(head + 0x164, list), part.put(head + 0x168, 2); // the first look has no changes
    part.local(list + 8, changes), part.put(list + 12, 2);
    part.put(changes, 1), part.put(changes + 4, 3), part.put(changes + 8, 1), part.put(changes + 12, 0xFF003300);
    part.put(changes + 0x38, 1), part.put(changes + 0x38 + 12, uint32_t(-2)), part.put(changes + 0x38 + 0x34, 0x77);
    Loaded l(part);
    CHECK(l.valid);
    auto& section = l.prop->sectionList[0];
    CHECK(section.numLooks == 2 && !section.looks[0].numChanges && section.looks[1].numChanges == 2);
    const Change *c = section.looks[1].changes;
    CHECK(c[0].hasParameter && c[0].parameter == 3 && !c[0].hasMaterial && c[0].Parameter(0) == 0 && c[0].Parameter(3) == 1);
    CHECK(std::fabs(c[0].Parameter(1) - .2f) < 1e-6f && c[1].Parameter(0) == -2 && c[1].material == 0x77);
    if (!native) return;
    part.put(list + 12, 99);
    CHECK(!Loaded(part).valid);
}

static void breaking() {
    using Stage_ = dtp::UberObjectProp::BreakStage;
    using Damage = UberObjectState::Damage;
    const auto fits = [](Stage_ s, Damage d, float before, float now, uint32_t hidden = 0) { return UberObjectState::Fits(s, d, before, now, hidden); };
    Stage_ s {};
    CHECK(!fits(s, {5, 1}, 5, 0)); // only steps
    s.kind = Stage_::HealthBelow, s.limit = 10;
    CHECK(fits(s, {5, 1}, 15, 10) && !fits(s, {5, 1}, 10, 5) && !fits(s, {5, 1}, 20, 11));
    s.kind = Stage_::HealthBelowByType, s.damageType = 1;
    CHECK(fits(s, {5, 1}, 15, 10) && !fits(s, {5, 2}, 15, 10) && !fits(s, {5, 1}, 10, 5));
    s.isOtherType = 1;
    CHECK(!fits(s, {5, 1}, 15, 10) && fits(s, {5, 2}, 15, 10));
    s.kind = Stage_::DamageAbove;
    CHECK(fits(s, {10, 1}, 5, 5) && !fits(s, {9, 1}, 15, 6));
    s.kind = Stage_::DamageType, s.type = 7;
    CHECK(fits(s, {0, 7}, 5, 5) && !fits(s, {50, 1}, 50, 0));
    uint8_t parts[] {2}, groups[] {1, 3};
    s.needsPart = 1, s.numParts = 1, s.parts = parts;
    CHECK(!fits(s, {0, 7, 2}, 5, 5) && fits(s, {0, 7, 4}, 5, 5));
    s.type = 0xE;
    CHECK(fits(s, {0, 0xE}, 5, 5)); // an explosion hits everything
    s.needsGroup = 1, s.numGroups = 2, s.groups = groups;
    CHECK(fits(s, {0, 0xE}, 5, 5, 1) && !fits(s, {0, 0xE}, 5, 5, 5));

    Object o;
    const auto f = [](float value) { return bits(value); };
    Section leaf{{{{0}, {plain()}, {}}, {{}, {plain()}, {}}}, {{0x32, 1}}};
    leaf.stages = {0}, leaf.health = 50.f;
    Section frame{{{{}, {}, {}}, {{}, {plain()}, {}}}, {}};
    frame.stages = {0, 1};
    o.sections = {leaf, frame, {{{}}, {}}};
    o.handlers = {{{{1, 7, 3}}, {}}, {{{0, 6, 0x4B, 1}}, {}}, {{{0, 6, 0x4B, 0}}, {}}};
    o.stages = {
        {1, f(0), {{5, {0}}, {4, {1, 1}}, {1, {1, 6u << 16}}, {8, {1, 2}}, {8, {1, 0xFF}}, {8, {9, 2}}, {11, {3}}, {6, {}}, {2, {f(0.5f), f(0.25f), 1}},
            {5, {0}, {Query{{{1, 1, 0, 0}}}}}}},
        {1, f(20), {{11, {1}}, {5, {0}}}, true}};
    {
        Run run(o);
        auto& state = run.state;
        CHECK(run.loaded.valid && state.CanBeHurt() && state.Health(0) == 50.f);
        state.Process(0.1f), run.host.take();
        state.Event(1);
        CHECK(!state.CanBeHurt());
        state.Hurt(0, {60, 1});
        state.Event(2);
        run.host.isProtected = true;
        state.Hurt(0, {60, 1});
        run.host.isProtected = false;
        state.Hurt(1, {60, 1}), state.Hurt(7, {60, 1}); // has no health, does not exist
        state.Hurt(0, {20, 1});
        CHECK(state.Health(0) == 30.f && !state.IsBroken(0));
        LOG("");
        state.Hurt(0, {60, 1});
        CHECK(!state.Health(0) && state.IsBroken(0) && !state.IsBroken(1) && run.host.hidden[0] == 4);
        LOG("o3 a1002 p106 a1001 e6");
        IS(0, -1), IS(1, 1);
        state.SendTrigger(0, 0x32), state.Hurt(0, {60, 1});
        const auto saved = state.Save();
        state.Process(0.5f);
        LOG("");
        CHECK(state.HasSection(0));
        state.Process(0.25f);
        LOG("a5");
        CHECK(!state.HasSection(0) && state.HasSection(1));

        Run again(o); // from a checkpoint
        again.state.Restore(saved);
        CHECK(again.state.IsBroken(0) && again.host.hidden[0] == 4 && again.state.GetState(0) == -1 && again.state.HasSection(0));
        again.host.take();
        again.state.Process(0.8f);
        CHECK(!again.state.HasSection(0));
    }
    o.health = 30.f; // of the whole object
    {
        Run run(o);
        auto& state = run.state;
        state.Process(0.1f), run.host.take();
        state.Hurt(1, {5, 0xC, 0, true}); // only for sections
        CHECK(state.Health() == 30.f);
        state.Hurt(1, {5, 7, 0, true}); // takes nothing, but is noticed
        CHECK(state.Health() == 30.f);
        IS(0, 1);
        LOG("a2");
        state.Hurt(1, {15, 1}); // the second stage, of the frame
        CHECK(state.Health() == 15.f && run.host.hidden[1] == 1 && !run.host.hidden[0] && !state.IsBroken(1));
        LOG("o3");
        state.Hurt(1, {15, 1}); // the first, of both. It runs its effects once
        CHECK(state.IsBroken(0) && state.IsBroken(1) && run.host.hidden[0] == 4 && run.host.hidden[1] == 1);
        state.Hurt(1, {15, 1});
        CHECK(!state.Health());
    }
    o.sections[2].states = {{{}, {{0x2C, {}, {}, 1u}}, {}}}; // a step that breaks
    {
        Run run(o);
        run.state.Process(0.1f);
        CHECK(run.host.hidden[1] == 1 && !run.state.IsBroken(1));
        run.state.Process(0.1f);
    }
}

static void highlights() {
    const dtp::HighlightSettings settings {100, 300, 10, 30, 0.01f};
    const cdc::Vector camera {1, 2, 3, 0}, ahead {0, 5, 0, 0};
    const auto at = [&](float distance, float degrees, bool anyAngle = false) {
        const float a = degrees * 3.14159265f / 180;
        const float s = HIGHLIGHT_Strength(settings, camera, ahead, {1 + distance * std::sin(a), 2 + distance * std::cos(a), 3, 0}, anyAngle);
        CHECK(s >= 0 && s <= 1);
        return s;
    };
    const auto near_ = [](float a, float b) { return std::fabs(a - b) < 1e-3f; };
    CHECK(at(50, 0) == 1 && near_(at(200, 0), .5f) && !at(300, 0) && !at(1000, 0));
    CHECK(near_(at(50, 20), .5f) && near_(at(200, 20), .25f) && !at(50, 31) && !at(50, 180) && at(50, 180, true) == 1);
    CHECK(at(0, 0) == 1); // inside of it
    CHECK(HIGHLIGHT_Strength(settings, camera, {0, 0, 0, 0}, {1, 52, 3, 0}, false) == 1);
}

int main() {
    for (int i = 0; i < 2; ++i) leaves(), hiddenParts(), door(), queries(), commands(), nesting(), transitions(), signals(), messages(), uses(), rays(), malformed(), screens(), computers(), newspapers(), motions(), attached(), checkpoints(), startEvents(), settings(), breaking(), looks(), highlights();
    std::puts("states, queries, commands, nesting, transitions, signals, uses, rays and malformed data checked");
}
