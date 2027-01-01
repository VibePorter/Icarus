#include "render.h"
#include "cdcResource/GenericSection.h"
#include "cdcResource/SectionRecord.h"
#include "game/Sequencer.h"
#include <array>
#include <bit>
#include <functional>
#include <map>
#include <string>

using Graph = SequencerGraph;
using C = Graph::Condition;
using A = Graph::Action;

// Writes the serialized layout from words. A pair of an offset and nothing else is a pointer.
struct Writer {
    Part part{7, 1, std::vector<char>(0x68)};
    uint32_t add(size_t bytes) {
        const auto at = uint32_t(part.bytes.size());
        part.bytes.resize((at + bytes + 3) & ~size_t(3));
        return at;
    }
    uint32_t words(const std::vector<uint32_t>& values) {
        const uint32_t at = add(values.size() * 4);
        for (uint32_t i = 0; i < values.size(); ++i) part.put(at + i * 4, values[i]);
        return at;
    }
    uint32_t text(const char* value) {
        const uint32_t at = add(std::strlen(value) + 1);
        std::strcpy(&part.bytes[at], value);
        return at;
    }
    void table(uint32_t field, uint32_t countField, uint32_t count, const std::vector<uint32_t>& values) {
        part.put(countField, count);
        part.local(field, words(values));
    }

    struct Item { uint32_t kind; uint32_t data; }; // with the offset of its data, 0 for none
    void item(uint32_t at, Item value) {
        part.put(at, value.kind);
        if (value.data) part.local(at + 4, value.data);
    }
    Item symbol(uint32_t kind, uint16_t value) { return {kind, words({value})}; }
    struct Exit { uint32_t target; Item condition; };

    std::vector<uint32_t> nodes; // offsets of data, name and exits
    void node(const char* type, uint32_t data, const std::vector<Exit>& exits) {
        const uint32_t list = add(exits.size() * 4 + 4);
        for (uint32_t i = 0; i < exits.size(); ++i) {
            const uint32_t condition = add(8), exit = add(0x14);
            item(condition, exits[i].condition);
            part.put(exit + 4, exits[i].target);
            part.local(exit + 0x10, condition);
            part.local(list + i * 4, exit);
        }
        nodes.insert(nodes.end(), {data, text(type), uint32_t(exits.size()), list});
    }
    void entry(Item trigger, std::vector<uint32_t> list, bool once, bool disabled, uint32_t target) {
        const uint32_t at = add(0x18);
        item(at + 4, trigger);
        if (!list.empty()) part.local(at + 0xC, words(list));
        part.put(at + 0x10, uint32_t(list.size() / 2));
        part.bytes[at + 0x14] = once, part.bytes[at + 0x15] = disabled;
        node("Entry", at, target == Graph::none ? std::vector<Exit>{} : std::vector<Exit>{{target, {}}});
    }
    void steps(const std::vector<Item>& actions, const std::vector<Exit>& exits) {
        const uint32_t at = add(0xC), list = add(actions.size() * 8 + 4);
        for (uint32_t i = 0; i < actions.size(); ++i) item(list + i * 8, actions[i]);
        part.local(at + 4, list);
        part.put(at + 8, uint32_t(actions.size()));
        node("Action", at, exits);
    }
    Part finish() {
        const uint32_t at = add(nodes.size() / 4 * 24);
        for (uint32_t i = 0; i < nodes.size() / 4; ++i) {
            part.local(at + i * 24 + 4, nodes[i * 4]);
            part.local(at + i * 24 + 8, nodes[i * 4 + 1]);
            part.put(at + i * 24 + 0x10, nodes[i * 4 + 2]);
            part.local(at + i * 24 + 0x14, nodes[i * 4 + 3]);
        }
        part.put(0x60, uint32_t(nodes.size() / 4));
        part.local(0x64, at);
        return part;
    }
};

static uint32_t bits(float value) { return std::bit_cast<uint32_t>(value); }

static bool read(const Part& part, Graph& graph) {
    GenericSection generic;
    ResolveSection* handlers[16] = {};
    handlers[7] = &generic;
    Part copy = part;
    copy.type = 0, handlers[0] = &generic;
    auto bytes = build({copy});
    drm::Plan plan;
    CHECK(drm::decode(bytes.data(), bytes.size(), plan));
    SectionRecord record;
    CHECK(record.load<storage>(plan, bytes.data(), handlers, 1, [](uint32_t, ResolveSection&, uint32_t) {}));
    const auto address = reinterpret_cast<uintptr_t>(record.get(0)->base());
    if (sizeof(void*) == 4) // without a record, like the game
        return readSequencer(SectionRecord(), address, uint32_t(part.bytes.size()), graph);
    return readSequencer(record, address, UINT32_MAX, graph);
}

static Part sample() {
    Writer w;
    w.part.put(4, 0x5D6);
    w.table(0x08, 0x0C, 2, {0x2DB02DB, 7, 0, 0, 0x2DC02DC, 7, 0, 0});
    w.table(0x10, 0x14, 2, {0x5071, 0x5072});
    w.table(0x30, 0x34, 1, {0x509B, 4});
    w.table(0x38, 0x3C, 1, {0x509C, 3});
    w.table(0x40, 0x44, 2, {5, 114, 4, 0xBEBE0072});
    w.table(0x58, 0x5C, 2, {0, 1, 0, 40});
    w.part.bytes[0x50] = 1;
    w.part.put(0x54, bits(2.5f));
    const uint32_t other = w.words({1});
    const uint32_t trigger = w.words({0, 6, 1, 0});
    w.part.local(trigger + 12, other);
    const uint32_t variable = w.words({77}), argument = w.add(0x48);
    w.part.put(argument, 2), w.part.put(argument + 4, 5);
    w.part.put(argument + 0x24, 3), w.part.bytes[argument + 0x24 + 0x10] = 1;
    w.part.local(argument + 0x24 + 0x18, variable);
    const uint32_t call = w.words({1, 7, 0, 2});
    w.part.local(call + 8, argument);
    const uint32_t list = w.words({1, 1, 99, 0}), enable = w.words({0, 2});
    w.part.local(enable, list);
    const uint32_t send = w.words({0x7BA5, 2, 0});
    w.part.local(send + 8, w.words({0x1111}));

    w.entry({C::Graph, w.words({1, 0})}, {1, 0}, true, false, 2);
    w.entry({C::Trigger, trigger}, {}, false, true, 2);
    w.steps({{A::CallScript, call}, {A::EnableEntries, enable}, {A::Graph, send}, {A::Command, w.words({0})}, {A::Video, w.words({0, 0, 5, 0x7CF7})}, {A::Comment, 0}, {99, 0}, {A::Briefing, w.words({0x205F, 1, 7})}, {A::Cinematic, w.words({1, 5, 1})}},
        {{0, {C::Timer, w.words({bits(1), bits(2)})}}, {1, w.symbol(C::Symbol, 0x20D4)}, {7, {C::Reaction, w.words({0})}},
         {0, {C::Variable, w.words({1, 1, 1, 40})}}, {0, {77, 0}}, {1, {C::Cinematic, w.words({1, 1, 0x2D})}}});
    w.node("Other", w.words({0}), {});
    return w.finish();
}

// What the player, a person and the screen are told
static void commands() {
    auto one = [](uint32_t kind, uint32_t a, uint32_t b, Graph& g) {
        Writer w;
        w.table(0x10, 0x14, 2, {0x5071, 0x5072});
        w.steps({{kind, w.words({a, b})}}, {});
        return read(w.finish(), g);
    };
    Graph g;
    for (uint32_t list : {0u, 1u}) // the way of somebody
        for (uint32_t index : {0u, 1u, 2u, 0x40000000u, ~0u}) {
            Writer w;
            w.table(0x10, 0x14, 2, {0x5071, 0x5072});
            w.table(0x18, 0x1C, 2, {0x10072, 0x20072});
            w.table(0x28, 0x2C, 2, {0x30072, 5, 0x40072, ~0u});
            w.steps({{A::Route, w.words({1, 2, list, index})}}, {});
            CHECK(read(w.finish(), g) == (index < 2 || index == ~0u));
            if (g.nodes.empty()) continue;
            const auto& args = g.nodes[0].actions[0].args;
            CHECK(args[0] == 1 && args[1] == 2);
            CHECK(args[2] == (index == ~0u ? ~0u : list ? 0x30072 + index * 0x10000 : 0x10072 + index * 0x10000));
            CHECK(args[3] == (list && !index ? 5 : ~0u));
        }
    for (auto [kind, a, b] : {std::array<uint32_t, 3>{A::Person, 1, 1}, {A::Person, 0, 3}, {A::Player, A::MoveTo, 1}, {A::Player, A::Input, 0}, {A::Player, A::ResetEffects, 500},
                              {A::Screen, A::Hud, 1}, {A::Screen, A::Mute, 0}, {A::Screen, 77, 77}}) {
        CHECK(one(kind, a, b, g));
        const auto& action = g.nodes[0].actions[0];
        CHECK(action.kind == kind && action.args[0] == a && action.args[1] == b);
    }
    Writer w;
    w.steps({{A::Screen, w.words({A::Fade, 1, bits(1.4f)})}}, {});
    CHECK(read(w.finish(), g) && g.nodes[0].actions[0].args[1] == 1 && g.nodes[0].actions[0].args[2] == bits(1.4f));
    auto turn = [](uint32_t player, uint32_t index, bool linked, Graph& g) {
        Writer w;
        w.table(0x10, 0x14, 2, {0x5071, 0x5072});
        const uint32_t data = w.words({1, 0, 0}), target = w.words({player, index});
        if (linked) w.part.local(data + 8, target);
        w.steps({{A::Person, data}}, {});
        return read(w.finish(), g);
    };
    CHECK(turn(1, ~0u, true, g) && g.nodes[0].actions[0].args[0] == 1 && g.nodes[0].actions[0].args[2] == A::ThePlayer);
    CHECK(turn(0, 1, true, g) && g.nodes[0].actions[0].args[2] == 1);
    CHECK(!turn(0, 2, true, g));
    CHECK(!one(A::Person, 2, 1, g) && !one(A::Player, A::MoveTo, 2, g)); // no such instance
}

static void layout() {
    Graph g;
    const Part part = sample();
    CHECK(read(part, g));
    CHECK(g.script == 0x5D6 && g.functions == (std::vector<uint16_t>{0x2DB, 0x2DC}) && g.instances == (std::vector<uint32_t>{0x5071, 0x5072}));
    CHECK(g.commands[0].instance == 0x509B && g.commands[0].number == 4 && g.reactions[0].number == 3 && g.variables[1] == 40);
    CHECK(g.hasCooldown && g.cooldown == 2.5f && g.nodes.size() == 4);
    CHECK(g.nodes[0].type == Graph::Node::Entry && g.nodes[0].once && !g.nodes[0].startsDisabled && g.nodes[0].exits[0].target == 2);
    CHECK(g.nodes[0].trigger.kind == C::Graph && g.nodes[0].trigger.args[0] == 1 && g.nodes[0].entries.size() == 1);
    CHECK(g.nodes[1].startsDisabled && g.nodes[1].trigger.args[1] == 6 && g.nodes[1].trigger.args[3] == 1);
    const auto& steps = g.nodes[2];
    CHECK(steps.type == Graph::Node::Steps && steps.actions.size() == 9 && steps.exits.size() == 6);
    CHECK(steps.actions[0].values.size() == 2 && steps.actions[0].values[0].value == 5 && !steps.actions[0].values[0].isVariable);
    CHECK(steps.actions[0].values[1].isVariable && steps.actions[0].values[1].variable == 77 && steps.actions[0].values[1].kind == Graph::Argument::Bool);
    CHECK(steps.actions[1].entries.size() == 2 && steps.actions[1].entries[1].node == 99 && steps.actions[2].args[2] == 0x1111);
    CHECK(steps.actions[4].kind == A::Video && steps.actions[4].args[0] == 0x7CF7 && !steps.actions[4].args[2]);
    CHECK(steps.actions[7].kind == A::Briefing && steps.actions[7].args[0] == 0x205F && steps.actions[7].args[1] == 1 && !steps.actions[7].args[2]);
    CHECK(g.cinematics.size() == 2 && g.cinematics[0].index == 5 && g.cinematics[1].index == 4 && g.cinematics[1].unit == 114);
    CHECK(steps.actions[8].args[0] == 1 && steps.actions[8].args[1] == 5 && steps.actions[8].args[2] == 1 && steps.exits[5].condition.args[2] == 0x2D);
    CHECK(steps.exits[1].condition.args[0] == 0x20D4 && steps.exits[3].condition.args[3] == 40);
    CHECK(g.nodes[3].type == Graph::Node::Unknown);

    // Counts and indices that are too large
    for (uint32_t field : {0x0C, 0x14, 0x34, 0x3C, 0x44, 0x5C, 0x60})
        for (uint32_t count : {0x4000u, 0x20000001u, UINT32_MAX}) {
            Part bad = part;
            bad.put(field, count);
            CHECK(!read(bad, g) && g.nodes.empty());
        }
    for (uint32_t field : {0x34, 0x3C, 0x14, 0x0C, 0x44, 0x5C}) { // what is used is not there
        Part bad = part;
        bad.put(field, 0);
        CHECK(!read(bad, g));
    }
    // Pointers out of the resource, and random damage, of which any result is fine
    for (size_t i = 0; i < part.fixups[0].size(); i += 2) {
        Part bad = part;
        bad.fixups[0][i + 1] = uint32_t(part.bytes.size());
        read(bad, g);
        bad.fixups[0][i + 1] = uint32_t(part.bytes.size()) - 4;
        read(bad, g);
    }
    for (uint32_t at = 0; at < part.bytes.size(); at += 4) {
        bool pointer = false;
        for (size_t i = 0; i < part.fixups[0].size(); i += 2) pointer |= part.fixups[0][i] == at;
        for (uint32_t value : {0u, 1u, 100u, 0x7FFFFFFFu, UINT32_MAX}) {
            if (pointer) break;
            Part bad = part;
            bad.put(at, value);
            read(bad, g);
        }
    }
    Part small = part;
    small.bytes.resize(0x64), small.fixups[0].clear();
    CHECK(!read(small, g));
}

// The game
struct Game : SequencerHost {
    std::map<uint32_t, std::shared_ptr<Graph>> graphs;
    std::map<uint32_t, int32_t> variables;
    std::string log;
    bool exists = false, loaded = false, cinematic = false;
    std::function<void()> onAct;

    struct Script : SequencerScript {
        std::string& log;
        explicit Script(std::string& log) : log(log) { log += "new "; }
        ~Script() override { log += "delete "; }
    };
    std::shared_ptr<const Graph> Find(uint32_t id) override { auto it = graphs.find(id); return it == graphs.end() ? nullptr : it->second; }
    bool GetBool(uint32_t id) override { return variables[id] != 0; }
    int32_t GetInt(uint32_t id) override { return variables[id]; }
    void SetVariable(const Graph::Action& a) override { variables[a.args[0]] = int32_t(a.args[2]); }
    float Random(float min, float) override { return min; }
    bool InstanceExists(uint32_t id) override { return exists && id == 50; }
    bool AllLoaded() override { return loaded; }
    bool CinematicLoaded(const Graph::Cinematic& c) override { return cinematic && c.index == 4; }
    uint32_t SpawnPoint() override { return 60; }
    std::unique_ptr<SequencerScript> CreateScript(uint32_t) override { return std::make_unique<Script>(log); }
    uint32_t Call(SequencerScript&, uint16_t function, const std::vector<Graph::Argument>&) override { log += "call" + std::to_string(function) + " "; return 0; }
    void Act(const Graph&, const Graph::Action& a) override {
        log += std::to_string(a.args[0]) + " ";
        if (onAct) onAct();
    }
    std::string take() { return std::exchange(log, {}); }
};

static C on(uint32_t kind, uint32_t a = 0, uint32_t b = 0, uint32_t c = 0, uint32_t d = 0) { return {kind, {a, b, c, d}}; }
static A act(uint32_t number) { A a; a.kind = A::Bark; a.args[0] = number; return a; }
static A action(uint32_t kind, uint32_t a = 0, uint32_t b = 0, uint32_t c = 0) { A r; r.kind = kind; r.args[0] = a, r.args[1] = b, r.args[2] = c; return r; }
static Graph::Node entry(C trigger, uint32_t target, bool once = false, std::vector<Graph::Enable> entries = {}, bool disabled = false) {
    Graph::Node n;
    n.type = Graph::Node::Entry, n.trigger = trigger, n.once = once, n.startsDisabled = disabled, n.entries = entries;
    if (target != Graph::none) n.exits.push_back({target, {}});
    return n;
}
static Graph::Node steps(std::vector<A> actions, std::vector<Graph::Exit> exits = {}) {
    Graph::Node n;
    n.type = Graph::Node::Steps, n.actions = std::move(actions), n.exits = std::move(exits);
    return n;
}

static void running() {
    Game game;
    Sequencer s(game);
    auto graph = [&](uint32_t id, std::vector<Graph::Node> nodes) -> Graph& {
        game.graphs[id] = std::make_shared<Graph>();
        game.graphs[id]->nodes = std::move(nodes);
        game.graphs[id]->instances = {50, 60};
        return *game.graphs[id];
    };
    s.Start(1);
    s.Stop(1), s.Pause(1, true), s.SendSymbol(1, 1), s.Update(1);
    CHECK(!s.IsPlaying(1) && !s.NumRunning());

    // Starts with itself, waits for time, then for a symbol, and ends
    graph(1, {entry(on(C::Graph, 1, 0), 1), steps({act(1)}, {{2, on(C::Timer, bits(1))}}), steps({act(2)}, {{3, on(C::Symbol, 7)}}),
        steps({act(3), action(A::Finish)})}).script = 5;
    graph(2, {entry(on(C::Graph, 1, 1), 1), steps({act(20)})}); // waits for the end of the first
    s.Start(2), s.Start(1), s.Start(1);
    CHECK(s.NumRunning() == 2 && s.IsPlaying(1) && game.take() == "new ");
    s.Update(.5f); // the entry and the first steps, whose time begins
    CHECK(game.take() == "1 ");
    s.Update(.6f);
    CHECK(game.take().empty());
    s.Pause(1, true), s.Update(5), s.Pause(1, false);
    CHECK(game.take().empty());
    s.Update(.6f);
    CHECK(game.take() == "2 ");
    s.SendSymbol(1, 8), s.SendSymbol(2, 7), s.Update(1);
    CHECK(game.take().empty());
    s.SendSymbol(1, 7), s.Update(1);
    CHECK(game.take() == "3 delete 20 " && !s.IsPlaying(1) && s.IsPlaying(2));
    s.Stop(2);
    CHECK(s.IsPlaying(2));
    s.Update(1);
    CHECK(!s.NumRunning());

    // An entry can be used again once its chain ended, unless it is only for once
    graph(3, {entry(on(C::Symbol, 1), 2), entry(on(C::Symbol, 2), 2, true), steps({act(5)}, {{3, {}}}), steps({act(6)})});
    s.Start(3);
    for (int i = 0; i < 2; ++i) {
        s.SendSymbol(3, 1), s.Update(1);
        CHECK(game.take() == "5 ");
        s.SendSymbol(3, 1), s.Update(1); // not enabled yet
        CHECK(game.take() == "6 ");
        s.Update(1);
    }
    for (int i = 0; i < 2; ++i) {
        s.SendSymbol(3, 2);
        for (int k = 0; k < 4; ++k) s.Update(1);
        CHECK(game.take() == (i ? "" : "5 6 "));
    }

    // Entries switch others on and off
    graph(4, {entry(on(C::Symbol, 1), 3, false, {{1, 1}, {2, 0}, {3, 1}, {9, 1}}), entry(on(C::Symbol, 2), 4, false, {}, true), entry(on(C::Symbol, 3), 5),
        steps({act(1)}), steps({act(2)}), steps({act(3)})});
    s.Start(4);
    auto send = [&](uint16_t symbol) { s.SendSymbol(4, symbol); for (int k = 0; k < 4; ++k) s.Update(1); return game.take(); };
    CHECK(send(2).empty() && send(3) == "3 ");
    // While the first chain runs the second is on and the third is off, after it the other way round
    CHECK(send(1) == "1 " && send(2).empty() && send(3) == "3 ");
    s.SendSymbol(4, 1), s.Update(1);
    CHECK(game.take() == "1 ");
    s.SendSymbol(4, 3), s.SendSymbol(4, 2), s.Update(1);
    CHECK(game.take() == "2 ");

    // Variables, at once and the first that fits
    graph(5, {entry(on(C::Graph, 5, 0), 1), steps({action(A::SetVariable, 8, 1, 3)}, {{2, on(C::Variable, 0, 8, 1, 3)}, {3, on(C::Variable, 0, 8, 1, 4)}, {4, on(C::Variable, 1, 0, 0, 1)}}),
        steps({act(1)}), steps({act(2)}), steps({act(3)})}).variables = {1};
    game.variables[8] = 4; // compared before the actions
    s.Start(5), s.Update(1), s.Update(1);
    CHECK(game.take() == "2 " && game.variables[8] == 3);
    // Without one that fits it is over and can begin again
    graph(6, {entry(on(C::Symbol, 1), 1), steps({act(4)}, {{0, on(C::Variable, 0, 8, 1, 99)}})});
    s.Start(6);
    for (int i = 0; i < 2; ++i) { s.SendSymbol(6, 1), s.Update(1), s.Update(1); CHECK(game.take() == "4 "); }

    // Things that happen
    graph(7, {entry(on(C::Reaction, 0), 9), entry(on(C::TalkedTo, 0, 0, 0), 9), entry(on(C::TalkedTo, 1, 0, 1), 9), entry(on(C::BarkEnded, 0, 5), 9),
        entry(on(C::Unit, 0x10000, 1, Graph::Loaded), 9), entry(on(C::Unit, 3, 0, Graph::Unloaded), 9), entry(on(C::Unit, 0x10000, 0, Graph::Loaded), 10),
        entry(on(C::Unit, 0, 0, Graph::InstanceExists), 11, true), entry(on(C::Unit, 0, 0, Graph::AllLoaded), 11, true),
        steps({act(9)}), steps({act(10)}), steps({act(11)}), entry(on(C::LineEnded, 1, 0), 9)}).reactions = {{70, 2}};
    s.Start(7);
    auto then = [&] { for (int k = 0; k < 4; ++k) s.Update(1); return game.take(); };
    bool usual = true;
    CHECK(!s.Reaction(70, 3) && !s.Reaction(71, 2) && s.Reaction(70, 2) && then() == "9 ");
    CHECK(s.Talk(50, usual) && !usual && then() == "9 " && s.Talk(60, usual) && usual && then() == "9 " && !s.Talk(61, usual));
    CHECK(!s.BarkEnded(50, 6) && !s.BarkEnded(60, 5) && s.BarkEnded(50, 5) && then() == "9 ");
    CHECK(!s.TalkEnded(50) && s.TalkEnded(60) && then() == "9 ");
    CHECK(s.Unit(8, Graph::Loaded) && then() == "9 " && !s.Unit(4, Graph::Unloaded) && s.Unit(3, Graph::Unloaded) && then() == "9 ");
    game.exists = true;
    CHECK(then() == "11 ");
    game.loaded = true;
    CHECK(then() == "11 ");

    s.Reset();
    graph(13, {entry(on(C::Movie, 5, 0, Graph::VideoStarted), 2), entry(on(C::Movie, 0, 0, Graph::VideoEnded), 2), steps({act(9)})});
    s.Start(13);
    CHECK(!s.Video(6, Graph::VideoStarted) && s.Video(5, Graph::VideoStarted) && then() == "9 ");
    CHECK(!s.Video(5, Graph::VideoSkipped) && s.Video(6, Graph::VideoEnded) && then() == "9 ");

    // Cinematics. A frame counts from when it is reached
    graph(14, {entry(on(C::Cinematic, 0, Graph::CinematicLoaded), 2, true), entry(on(C::Cinematic, 1, Graph::CinematicStarted), 3),
        steps({act(1)}, {{3, on(C::Cinematic, 0, Graph::CinematicFrame, 45)}}), steps({act(2)}, {{4, on(C::Cinematic, 0, Graph::CinematicEnded)}}), steps({act(3)})}).cinematics = {{4, 114}, {4, 115}};
    s.Start(14);
    CHECK(then().empty() && !s.Cinematic(4, 114, Graph::CinematicStarted, 0) && !s.Cinematic(5, 115, Graph::CinematicStarted, 0));
    game.cinematic = true;
    CHECK(then() == "1 " && !s.Cinematic(4, 114, Graph::CinematicFrame, 44) && !s.Cinematic(4, 115, Graph::CinematicFrame, 45) && then().empty());
    CHECK(s.Cinematic(4, 114, Graph::CinematicFrame, 60) && then() == "2 " && !s.Cinematic(4, 114, Graph::CinematicSkipped, 0));
    CHECK(s.Cinematic(4, 114, Graph::CinematicEnded, 0) && then() == "3 " && s.Cinematic(4, 115, Graph::CinematicStarted, 0) && then() == "2 ");

    // A skip must not leave a step that waits for a frame only. The skip comes before the end, and wins
    s.Reset();
    graph(15, {entry(on(C::Graph, 15, 0), 1), steps({act(1)}, {{2, on(C::Cinematic, 0, Graph::CinematicFrame, 45)}}),
        steps({act(2)}, {{3, on(C::Cinematic, 0, Graph::CinematicFrame, 90)}, {3, on(C::Cinematic, 0, Graph::CinematicEnded)}, {4, on(C::Cinematic, 0, Graph::CinematicSkipped)}}),
        steps({act(3)}), steps({act(4)})}).cinematics = {{4, 114}};
    CHECK(s.CanSkip(4, 114));
    s.Start(15);
    CHECK(then() == "1 " && !s.CanSkip(4, 114) && s.CanSkip(5, 114) && s.CanSkip(4, 115));
    CHECK(s.Cinematic(4, 114, Graph::CinematicFrame, 45) && s.CanSkip(4, 114) && then() == "2 " && s.CanSkip(4, 114));
    CHECK(s.Cinematic(4, 114, Graph::CinematicSkipped, 0) && then() == "4 " && !s.Cinematic(4, 114, Graph::CinematicEnded, 0) && then().empty());

    // Graphs that start and stop each other, and themselves
    graph(8, {entry(on(C::Graph, 8, 0), 1), steps({action(A::Graph, 9, 0), action(A::Graph, 9, 2, 4)}, {{2, on(C::Graph, 9, 1)}}), steps({action(A::Graph, 8, 1)})});
    graph(9, {entry(on(C::Symbol, 4), 1), steps({act(12)}, {{2, on(C::Timer, bits(1))}}), steps({action(A::Graph, 9, 1)})});
    s.Start(8);
    for (int k = 0; k < 8; ++k) s.Update(.6f);
    CHECK(game.take() == "12 " && !s.IsPlaying(8) && !s.IsPlaying(9));

    // The time until it can start again counts from its first entry
    for (float cooldown : {3.f, -1.f}) {
        s.Reset();
        Graph& g = graph(10, {entry(on(C::Graph, 10, 0), 1), steps({act(1), action(A::Finish)})});
        g.hasCooldown = true, g.cooldown = cooldown;
        s.Start(10), s.Update(.5f), s.Update(.5f);
        CHECK(game.take() == "1 " && !s.IsPlaying(10));
        s.Start(10);
        CHECK(!s.IsPlaying(10));
        s.Update(2.5f), s.Start(10);
        CHECK(s.IsPlaying(10) == (cooldown > 0));
    }

    // The data goes away, also during an action, or is another one
    s.Reset();
    graph(11, {entry(on(C::Graph, 11, 0), 1), steps({act(1), act(2)}, {{1, on(C::Timer, bits(1))}}) });
    s.Start(11);
    game.onAct = [&] { game.graphs.erase(11); s.Stop(11); };
    s.Update(1);
    CHECK(game.take() == "1 2 ");
    s.Update(1);
    CHECK(!s.NumRunning());
    game.onAct = {};
    graph(11, {entry(on(C::Graph, 11, 0), Graph::none)});
    s.Start(11), s.Update(1);
    CHECK(s.IsPlaying(11));
    graph(11, {entry(on(C::Graph, 11, 0), 500)}); // no such node
    s.Update(1);
    CHECK(!s.NumRunning());
    s.Start(11), s.Update(1), s.Update(1);
    CHECK(s.IsPlaying(11));
    graph(12, {{}, entry(on(C::Graph, 12, 0), 0)}).script = 1; // of an unknown type
    s.Start(12), s.Update(1), s.Update(1);
    s.Reset();
    CHECK(!s.NumRunning() && game.take() == "new delete ");
}

// A graph goes on where it was when the level was loaded again
static void checkpoints() {
    Game game;
    Sequencer s(game);
    auto& graph = *(game.graphs[1] = std::make_shared<Graph>());
    graph.instances = {50}, graph.cinematics = {{4, 1}}, graph.script = 5, graph.hasCooldown = true, graph.cooldown = -1;
    graph.nodes = {entry(on(C::Graph, 1, 0), 1, true), steps({act(1)}, {{2, on(C::Timer, bits(1))}}),
        steps({act(2)}, {{3, on(C::BarkEnded, 0, 7)}}), steps({act(3)}, {{4, on(C::Cinematic, 0, Graph::CinematicLoaded)}}), steps({act(4)}, {{5, on(C::Symbol, 9)}}),
        steps({act(5), action(A::Finish)}), entry(on(C::Symbol, 8), 4)};
    game.graphs[2] = std::make_shared<Graph>(graph);
    game.graphs[2]->nodes[0].trigger = on(C::Graph, 2, 0), game.graphs[2]->hasCooldown = false;
    auto load = [&] { s.Reset(), s.Start(1), s.Start(2), game.take(); }; // as the level does it
    const auto bark = [](const Graph&, const C& c) { return c.kind == C::BarkEnded; };

    s.Start(1), s.Update(.5f), s.Update(.7f);
    CHECK(game.take() == "new 1 " && !s.Waits(bark));
    const auto early = s.Save();
    s.Update(.4f);
    CHECK(game.take() == "2 " && s.Waits(bark));
    s.BarkEnded(50, 7), s.Update(.1f);
    CHECK(game.take() == "3 " && !s.Waits(bark));
    const auto late = s.Save();

    for (int again = 0; again < 2; ++again) {
        load();
        s.Restore(early); // the second one did not run then
        CHECK(s.NumRunning() == 1 && s.IsPlaying(1) && game.take() == "delete ");
        s.Update(.2f);
        CHECK(game.take().empty()); // neither the start nor the first steps again
        s.Update(.2f);
        CHECK(game.take() == "2 ");
    }
    load();
    s.Restore(late);
    CHECK(game.take() == "0 delete "); // loads its cinematic again
    game.cinematic = true, s.Update(.1f);
    CHECK(game.take() == "4 ");
    const auto last = s.Save();
    s.Reset(), game.take();
    s.Restore(last); // before the level has started it
    CHECK(game.take() == "new ");
    s.SendSymbol(1, 9), s.Update(.1f), s.Update(.1f);
    CHECK(game.take() == "5 delete " && !s.IsPlaying(1));
    s.Start(1);
    CHECK(!s.IsPlaying(1)); // it cannot start again

    graph.nodes.pop_back(); // other data, or none
    s.Restore(last);
    CHECK(!s.NumRunning());
    game.graphs.clear();
    s.Restore(last);
    CHECK(!s.NumRunning());
}

int main() {
    commands();
    layout();
    running();
    checkpoints();
}
