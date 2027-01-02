#include "render.h"
#include "cdcResource/ConversationData.h"
#include "cdcResource/GenericSection.h"
#include "cdcResource/SectionRecord.h"
#include "game/Conversation.h"
#include <bit>
#include <filesystem>
#include <functional>
#include <map>
#include <string>

using Node = Conversation::Node;
using Q = Conversation::Query;
using A = Conversation::Action;

static uint32_t bits(float value) { return std::bit_cast<uint32_t>(value); }

// Writes the serialized layout from words
struct Writer {
    enum : uint32_t { HEAD = 0x10, FIRST = HEAD + 0x50, GRAPH = HEAD + 0x60, SIZE = HEAD + 0x78 };
    Part part{7, 1, std::vector<char>(SIZE)};
    struct List { uint32_t node, exit, at; };
    std::vector<List> lists; // of tests, the value of an exit points to it
    std::vector<uint32_t> values; // offsets of those of the exits, by node
    std::vector<uint32_t> firstValue;
    std::vector<uint32_t> nodes; // offsets of the name, data and exits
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
    struct Exit { uint32_t target, value = 0, second = 0; std::vector<uint32_t> more; };
    std::map<uint32_t, uint32_t> words14, words1C; // who speaks, by node
    void node(const char* type, uint32_t data, const std::vector<Exit>& exits) {
        const uint32_t name = add(std::strlen(type) + 1), list = add(exits.size() * 4 + 4);
        std::strcpy(&part.bytes[name], type);
        firstValue.push_back(uint32_t(values.size()));
        for (uint32_t i = 0; i < exits.size(); ++i) {
            std::vector<uint32_t> all{exits[i].value, exits[i].second};
            all.insert(all.end(), exits[i].more.begin(), exits[i].more.end());
            const uint32_t value = words(all), exit = words({uint32_t(nodes.size() / 4), exits[i].target, 0, 0, 0});
            part.local(exit + 0x10, value);
            values.push_back(value);
            part.local(list + i * 4, exit);
        }
        nodes.insert(nodes.end(), {name, data, uint32_t(exits.size()), list});
    }
    Part finish() {
        for (auto& l : lists) part.local(values[firstValue[l.node] + l.exit], l.at);
        part.put(4, 3);
        part.local(8, HEAD);
        const uint32_t at = add(nodes.size() / 4 * 0x2C);
        for (uint32_t i = 0; i < nodes.size() / 4; ++i) {
            part.local(at + i * 0x2C + 0xC, nodes[i * 4]);
            if (nodes[i * 4 + 1]) part.local(at + i * 0x2C + 8, nodes[i * 4 + 1]);
            part.put(at + i * 0x2C + 0x14, words14[i]), part.put(at + i * 0x2C + 0x1C, words1C[i]);
            part.put(at + i * 0x2C + 0x20, nodes[i * 4 + 2]);
            part.local(at + i * 0x2C + 0x24, nodes[i * 4 + 3]);
        }
        part.put(GRAPH, uint32_t(nodes.size() / 4));
        part.local(GRAPH + 4, at);
        return part;
    }
};

static bool read(const Part& part, Conversation& conversation) {
    GenericSection generic;
    ResolveSection* handlers[16] = {};
    for (auto& handler : handlers) handler = &generic;
    Part copy = part;
    copy.type = 0;
    auto bytes = build({copy});
    drm::Plan plan;
    CHECK(drm::decode(bytes.data(), bytes.size(), plan));
    SectionRecord record;
    CHECK(record.load<storage>(plan, bytes.data(), handlers, 1, [](uint32_t, ResolveSection&, uint32_t) {}));
    const auto address = reinterpret_cast<uintptr_t>(record.get(0)->base());
    if (sizeof(void*) == 4) // without a record, like the game
        return readConversation(SectionRecord(), address, uint32_t(part.bytes.size()), conversation);
    return readConversation(record, address, UINT32_MAX, conversation);
}

static Part sample() {
    Writer w;
    w.part.put(0, 0x99990123);
    w.part.put(w.HEAD + 0xC, 0x5F1);
    w.part.put(w.FIRST, 1);
    w.part.put(w.HEAD + 0x70, 0x213D0001);
    w.part.put(w.HEAD + 0x14, 2);
    w.part.local(w.HEAD + 0x10, w.words({0x24E024E, 7, 0, 0, 0x24F024F, 3, 0, 0}));
    const uint32_t query = w.words({0, 2}), queries = w.words({2, 0, 2, 0, 5, 0, 0, 0});
    w.part.local(query, queries), w.part.local(queries + 4, w.words({0x666, 1, 3}));
    const uint32_t actions = w.words({0, 5, 0}), list = w.words({10, 0, 11, 0, 13, 0, 15, 0, 7, 0}), send = w.words({0x20, 2, 0});
    w.part.local(actions, list), w.part.local(list + 4, send), w.part.local(send + 8, w.words({0x1111}));
    w.part.local(list + 12, w.words({0x77, 0, 1})), w.part.local(list + 28, w.words({0x7CC5, 1}));
    w.node("Line", w.words({0x2DE, 0, bits(.5f), 0x1234, 0x9999001E, 0, 0, 0}), {{1}});
    w.node("Query", query, {{2, 0, 1}, {3, 0, 0}});
    w.node("Actions", actions, {{3, 0}, {4, 1}});
    w.node("Call Function", w.words({0, 1, 3, 0, 0}), {{0, 1}, {Conversation::none, 0}});
    w.node("Delay", w.words({bits(2.f)}), {});
    w.node("Random", 0, {{0}, {1}});
    w.node("Shop", 0, {{0}});
    const uint32_t tests = w.words({2, 1, 5, 2, 4, 1, 9, 0});
    w.node("SmartScript", w.words({1, 0, 4, 0x45E, 0, 0, 0, 0}), {{0, 0, 2}, {1, 0, 0}});
    w.lists.push_back({7, 0, tests});
    w.node("Choice", w.words({0, 0, 0, 0, 1}), {{1, 0, 0x01BA01B9, {0, 602, 0, 0}}, {2, 2, 0x01BB, {0, 602, 5, 0}}});
    w.part.local(w.values[w.firstValue[8]] + 8, w.words({0x534559})); // "YES"
    return w.finish();
}

// A conversation of people. The Writer makes briefings
static Part talk() {
    Writer w;
    auto speech = [&](uint32_t how, uint32_t lane, uint32_t sound, uint32_t animation) {
        const uint32_t data = w.words({how, 0, 0, lane, 0, bits(15)});
        w.part.local(data + 4, w.words({sound, animation}));
        return data;
    };
    w.part.put(w.HEAD + 0x70, 2);
    w.part.put(w.HEAD + 0x14, 1);
    w.part.local(w.HEAD + 0x10, w.words({0x24E, 7, 0, 0}));
    w.words1C = {{0, 1}, {1, Conversation::none}, {2, 5}, {3, Conversation::none}};
    w.words14 = {{2, 1}};
    w.node("Animation", speech(0x10001, 0, 0x5CAB, 0), {{1}});
    w.node("Animation", speech(0x10001, 4, 0x5CAC, 9), {{2}});
    w.node("Animation", speech(0x20003, 0, 0x5CAD, 0), {{3}});
    w.node("Player", w.words({0x5CA0, 0, 1}), {{4}});
    w.node("Sound", w.words({0x5CA1, 0, 1}), {{5}});
    w.node("Camera Track", 0, {{6}});
    w.node("Set Emotion", 0, {{7}});
    w.node("Choice", w.words({1, 0, 0, 0, 0}), {{0, 0, 1, {0, 0, 3, 0}}, {1, 1, 2, {0, 0, 4, 0}}});
    const uint32_t at = w.firstValue[7];
    w.part.local(w.values[at] + 0x14, w.words({0, 0, 0, 0}));
    const uint32_t queries = w.words({0, 1}), query = w.words({2, 0, 0, 0});
    w.part.local(w.values[at + 1] + 0x14, queries), w.part.local(queries, query), w.part.local(query + 4, w.words({0x666, 1, 3}));
    Part part = w.finish();
    part.put(4, Conversation::Talk);
    return part;
}

static void people() {
    Conversation c;
    const Part part = talk();
    CHECK(read(part, c) && c.kind == Conversation::Talk && c.first == 2 && c.nodes.size() == 8);
    auto line = [&](size_t i) { return c.nodes[i].line; };
    CHECK(c.nodes[0].type == Node::Speech && line(0).sound == 0x5CAB && line(0).role == 1 && !line(0).byPlayer && line(0).waits && !line(0).hasAnimation);
    CHECK(line(1).sound == 0x5CAC && line(1).role == 0 && !line(1).waits && line(1).hasAnimation);
    CHECK(line(2).isBark && !line(2).sound && line(2).byPlayer);
    CHECK(c.nodes[3].type == Node::Speech && line(3).byPlayer && line(3).sound == 0x5CA0 && line(4).byPlayer && line(4).sound == 0x5CA1);
    CHECK(c.nodes[5].type == Node::Shown && c.nodes[6].type == Node::Shown && c.nodes[6].name == "Set Emotion");
    const auto& exits = c.nodes[7].exits;
    CHECK(exits[0].option.condition == 3 && exits[0].option.function == 0);
    CHECK(exits[1].option.condition == 4 && exits[1].option.queries.size() == 1 && exits[1].option.queries[0].args[0] == 0x666);
    Part without = part; // the function that the option asks
    without.put(Writer::HEAD + 0x14, 0);
    CHECK(!read(without, c));
    for (size_t i = 0; i < part.fixups[0].size(); i += 2)
        for (uint32_t before : {0u, 1u, 4u, 8u}) {
            Part bad = part;
            bad.fixups[0][i + 1] = uint32_t(part.bytes.size()) - before;
            read(bad, c);
        }

    // What an instance knows about it
    auto instance = [&](Part data, uint32_t at, TalkData& out) {
        GenericSection generic;
        ResolveSection* handlers[16] = {};
        for (auto& handler : handlers) handler = &generic;
        data.type = 0;
        auto bytes = build({data});
        drm::Plan plan;
        CHECK(drm::decode(bytes.data(), bytes.size(), plan));
        SectionRecord record;
        CHECK(record.load<storage>(plan, bytes.data(), handlers, 1, [](uint32_t, ResolveSection&, uint32_t) {}));
        return readTalk(record, reinterpret_cast<uintptr_t>(record.get(0)->base()) + at, out);
    };
    Part data{7, 1, std::vector<char>(0x38)};
    data.put(8, 0x5CC2), data.put(0x1C, 2), data.local(0x18, 0x20);
    data.put(0x20, 501), data.put(0x28, 502), data.put(0x2C, 1);
    TalkData out;
    CHECK(instance(data, 8, out) && out.conversation == 0x5CC2 && out.people.size() == 2);
    CHECK(out.people[0].instance == 501 && !out.people[0].role && out.people[1].instance == 502 && out.people[1].role == 1);
    for (uint32_t count : {4u, 33u, 0x20000001u, UINT32_MAX}) {
        Part bad = data;
        bad.put(0x1C, count);
        CHECK(!instance(bad, 8, out) && out.people.empty());
    }
    CHECK(!instance(data, 0x24, out)); // ends too early
    data.put(0x1C, 0);
    CHECK(instance(data, 8, out) && out.people.empty());
}

static void layout() {
    Conversation c;
    const Part part = sample();
    CHECK(read(part, c));
    CHECK(c.kind == Conversation::Briefing && c.symbol == 0x123 && c.number == 0x213D && c.script == 0x5F1 && c.first == 1 && c.nodes.size() == 9);
    CHECK(c.functions.size() == 2 && c.functions[1].name == 0x24F && c.functions[1].returns == Conversation::Function::Bool);
    const auto& line = c.nodes[0].line;
    CHECK(c.nodes[0].type == Node::Line && line.speaker == 0x2DE && line.delay == .5f && line.sound == 0x1234 && line.text == 0x1E);
    const auto& query = c.nodes[1];
    CHECK(query.queries.size() == 2 && query.queries[0].args[0] == 0x666 && query.queries[0].args[2] == 3 && query.queries[0].then == 2 && query.queries[1].kind == 5);
    CHECK(query.exits.size() == 2 && query.exits[0].target == 2 && query.exits[0].second == 1);
    const auto& actions = c.nodes[2].actions;
    CHECK(actions.size() == 5 && actions[0].args[2] == 0x1111 && actions[1].args[2] == 1 && actions[3].args[0] == 0x7CC5 && actions[4].kind == 7);
    CHECK(c.nodes[2].exits[1].value == 1 && c.nodes[3].type == Node::Call && c.nodes[3].function == 1 && c.nodes[3].exits[1].target == Conversation::none);
    CHECK(c.nodes[4].delay == 2.f && c.nodes[5].type == Node::Random && c.nodes[6].type == Node::Unknown && c.nodes[6].name == "Shop");
    const auto& smart = c.nodes[7];
    CHECK(smart.type == Node::SmartScript && smart.variable == 0x45E && smart.variableType == Node::Int && smart.exits.size() == 2 && smart.exits[1].tests.empty());
    const auto& tests = smart.exits[0].tests;
    CHECK(tests.size() == 2 && tests[0].compare == 2 && tests[0].value == 5 && tests[0].then == 2 && tests[1].compare == 4 && tests[1].value == 9);

    const auto& yes = c.nodes[8].exits[0].option, &no = c.nodes[8].exits[1].option;
    CHECK(c.nodes[8].type == Node::Choice && yes.place == 0 && yes.label == 0x1B9 && yes.text == 0x1BA && yes.name == "YES" && !yes.condition);
    CHECK(no.place == 2 && no.label == 0x1BB && !no.text && no.name.empty() && no.condition == 5);

    for (uint32_t field : {uint32_t(Writer::HEAD + 0x14), uint32_t(Writer::GRAPH)})
        for (uint32_t count : {0x4000u, 0x20000001u, UINT32_MAX}) {
            Part bad = part;
            bad.put(field, count);
            CHECK(!read(bad, c) && c.nodes.empty());
        }
    Part without = part;
    without.put(Writer::HEAD + 0x14, 1); // a function that is used
    CHECK(!read(without, c));
    Writer none; // a call of no function, as in retail
    none.node("Call Function", none.words({0, Conversation::none, 0, 0, 0}), {{0}});
    CHECK(read(none.finish(), c) && c.nodes[0].function == Conversation::none);
    // Pointers out of the resource, and random damage, of which any result is fine
    for (size_t i = 0; i < part.fixups[0].size(); i += 2)
        for (uint32_t before : {0u, 1u, 4u, 8u}) {
            Part bad = part;
            bad.fixups[0][i + 1] = uint32_t(part.bytes.size()) - before;
            read(bad, c);
        }
    for (uint32_t at = 0; at < part.bytes.size(); at += 4) {
        bool pointer = false;
        for (size_t i = 0; i < part.fixups[0].size(); i += 2) pointer |= part.fixups[0][i] == at;
        for (uint32_t value : {0u, 1u, 100u, 0x7FFFFFFFu, UINT32_MAX}) {
            if (pointer) break;
            Part bad = part;
            bad.put(at, value);
            read(bad, c);
        }
    }
    Part small = part;
    small.bytes.resize(0x60), small.fixups[0] = {8, Writer::HEAD};
    CHECK(!read(small, c));
}

// The game
struct Game : ConversationHost {
    std::map<uint32_t, std::shared_ptr<Conversation>> all;
    std::map<uint32_t, int32_t> objectives, variables;
    std::string log;
    bool commentary = false, speaks = false;
    uint32_t random = 0, result = 0;
    std::function<void(const A&)> onAct;

    struct Script : SequencerScript {};
    std::shared_ptr<const Conversation> Find(uint32_t id) override { auto it = all.find(id); return it == all.end() ? nullptr : it->second; }
    bool UsesCommentary() override { return commentary; }
    bool IsDeveloper(uint32_t speaker) override { return speaker == 9; }
    void Say(const Conversation::Line& line) override { log += std::to_string(line.sound) + " "; speaks = true; }
    bool IsSpeaking() override { return speaks; }
    void StopSpeaking() override { log += "quiet "; speaks = false; }
    uint32_t Random(uint32_t count) override { return std::min(random, count - 1); }
    int32_t ObjectiveState(uint32_t id) override { return objectives[id]; }
    bool GetBool(uint32_t id) override { return variables[id] != 0; }
    int32_t GetInt(uint32_t id) override { return variables[id]; }
    std::unique_ptr<SequencerScript> CreateScript(uint32_t type) override { return type == 1 ? std::make_unique<Script>() : nullptr; }
    uint32_t Call(SequencerScript&, uint16_t function) override { log += "call" + std::to_string(function) + " "; return result; }
    void Act(const A& a) override { log += "act" + std::to_string(a.args[0]) + " "; if (onAct) onAct(a); }
    void Missing(const char* what) override { log += std::string("(") + what + ") "; }
    std::string take() { return std::exchange(log, {}); }

    void add(uint32_t id, std::vector<Node> nodes) {
        all[id] = std::make_shared<Conversation>();
        all[id]->kind = Conversation::Briefing;
        all[id]->nodes = std::move(nodes);
    }
};

static Node make(Node::Type type, std::vector<Conversation::Exit> exits = {}) {
    Node n;
    n.type = type, n.name = "Thing", n.exits = std::move(exits);
    return n;
}
static Node line(uint32_t sound, std::vector<Conversation::Exit> exits = {}, float delay = 0, uint32_t speaker = 1) {
    Node n = make(Node::Line, std::move(exits));
    n.line = {speaker, delay, sound, 0xFFFF};
    return n;
}

static void running() {
    Game game;
    Briefings b(game);
    auto frames = [&](int count) { while (count--) b.Update(1); return game.take(); };
    auto spoken = [&] { game.speaks = false; return frames(4); };

    // Lines, each after its delay and the end of the one before
    game.add(1, {line(10, {{1}}), line(11, {{Conversation::none}}, 2.5f)});
    b.Play(1);
    CHECK(!b.IsAnyPlaying() && frames(5) == "10 " && b.IsPlaying(1) && !b.IsPlaying(2) && !b.WasHeard(1));
    CHECK(spoken().empty() && frames(1) == "11 ");
    b.Play(1); // runs already
    CHECK(spoken().empty() && !b.IsAnyPlaying() && b.WasHeard(1));

    // One with a sound lasts for its delay at least, one without is only a pause
    game.add(9, {line(12, {}, 3)}), b.Play(9);
    CHECK(frames(5) == "12 ");
    game.speaks = false, frames(2);
    CHECK(b.IsPlaying(9) && frames(1).empty() && !b.IsAnyPlaying());

    // One after the other, and stopping
    game.add(2, {line(20)}), game.add(3, {line(30)});
    b.Play(1), b.Play(2), b.Play(3);
    CHECK(frames(4) == "10 ");
    b.Stop(2), b.Stop(1);
    CHECK(frames(4) == "quiet 30 " && b.WasHeard(1) && !b.WasHeard(2));
    b.Stop(3), b.Stop(99);
    frames(4);
    CHECK(!b.IsAnyPlaying());
    b.Play(77), b.Play(2);
    CHECK(frames(3) == "(a briefing that is not loaded) 20 ");
    b.Reset();
    CHECK(game.take() == "quiet " && !b.IsAnyPlaying() && !b.WasHeard(1));
    game.add(4, {line(1)}), game.all[4]->kind = Conversation::Talk;
    b.Play(4);
    CHECK(frames(3) == "(a briefing that is not loaded) ");

    // Steps that take no time
    auto query = [](std::vector<Q> queries) { Node n = make(Node::Query, {{1, 0, 1}, {2, 0, 0}}); n.queries = std::move(queries); return n; };
    auto ask = [&](std::vector<Q> queries) { game.add(5, {query(std::move(queries)), line(1), line(2)}); b.Play(5); auto said = frames(2); b.Reset(), game.speaks = false, game.take(); return said; };
    game.objectives[6] = 3;
    const Q yes{Q::Objective, {6, 0, 3}}, no{Q::Objective, {6, 1, 3}};
    auto with = [](Q q, uint32_t then) { q.then = then; return q; };
    CHECK(ask({yes}) == "1 " && ask({no}) == "2 " && ask({}) == "1 ");
    CHECK(ask({with(yes, 1), no}) == "2 " && ask({with(no, 2), yes}) == "1 " && ask({with(no, 1), yes}) == "2 ");
    CHECK(ask({{4}}) == "(a question about people or items) ");

    using T = Conversation::Test;
    auto smart = [&](uint32_t type, int32_t value, std::vector<T> tests, std::vector<T> others = {}) {
        Node n = make(Node::SmartScript, {{1}, {2}});
        n.variable = 30, n.variableType = type, n.exits[0].tests = std::move(tests), n.exits[1].tests = std::move(others);
        game.variables[30] = value, game.random = 1;
        game.add(5, {n, line(1), line(2)}), b.Play(5);
        auto said = frames(2);
        b.Reset(), game.speaks = false, game.take();
        return said;
    };
    // -1, 0 and 1 against 0 for each comparison. The second exit is the random one if none fits
    const char* expected[] {"1 2 2 ", "1 1 2 ", "2 1 2 ", "1 2 1 ", "2 2 1 ", "2 1 1 ", "2 2 2 "};
    for (uint32_t how = 0; how < 7; ++how)
        CHECK(smart(Node::Int, -1, {{how, 0}}) + smart(Node::Int, 0, {{how, 0}}) + smart(Node::Int, 1, {{how, 0}}) == expected[how]);
    CHECK(smart(Node::Bool, 7, {{T::Equal, 1}}) == "1 " && smart(Node::Bool, 0, {{T::Equal, 1}}, {{T::Equal, 0}}) == "2 ");
    CHECK(smart(Node::Int, 2, {{T::Equal, 1, 2}, {T::Equal, 2}}) == "1 " && smart(Node::Int, 2, {{T::Equal, 1, 1}, {T::Equal, 2}}) == "2 ");
    CHECK(smart(Node::Int, 1, {{T::Equal, 1, 2}, {T::Equal, 9, 1}, {T::Equal, 3}}) == "2 "); // from left to right
    CHECK(smart(Node::Float, 1, {{T::Equal, 1}}) == "(a SmartScript that is not a bool or int variable) ");

    // A choice waits until the player accepts an option
    auto offer = [&](std::vector<uint32_t> places, uint32_t condition = 0) {
        Node n = make(Node::Choice, {{1}, {2}, {1}});
        n.exits.resize(places.size());
        for (size_t i = 0; i < places.size(); ++i) n.exits[i].option.place = places[i];
        if (!places.empty()) n.exits.back().option.condition = condition;
        b.Reset(), game.speaks = false, game.take();
        game.add(5, {n, line(1), line(2)}), b.Play(5);
        return frames(9);
    };
    CHECK(offer({0, 2}).empty() && b.IsPlaying(5) && b.Current()->Options() && b.Current()->ActiveOption() == Conversation::none);
    b.Current()->Accept(); // nothing is active
    CHECK(frames(3).empty() && b.Current()->Options());
    b.Current()->Activate(1), b.Current()->Activate(7);
    CHECK(b.Current()->ActiveOption() == Conversation::none);
    b.Current()->Activate(0), b.Current()->Activate(2), b.Current()->Activate(3);
    CHECK(b.Current()->ActiveOption() == 2 && frames(3).empty());
    b.Current()->Accept();
    CHECK(frames(2) == "2 " && !b.Current()->Options());
    b.Current()->Activate(0), b.Current()->Accept(); // there is nothing to choose now
    CHECK(b.Current()->ActiveOption() == 2);
    offer({3, 3}), b.Current()->Activate(3), b.Current()->Accept(); // the first of the same place
    CHECK(frames(2) == "1 ");
    offer({0, 2}), b.Stop(5);
    CHECK(!b.Current()->Options() && frames(1).empty() && !b.IsAnyPlaying() && !b.Current());
    CHECK(offer({0, 2}, 5) == "(a condition of an option) " && !b.IsAnyPlaying());
    CHECK(offer({0, 4}) == "(an option for a social augmentation) " && b.IsPlaying(5) && offer({}).empty() && !b.IsAnyPlaying());
    { // the same choice twice in a row starts afresh
        Node n = make(Node::Choice, {{0}});
        game.add(5, {n}), b.Play(5), frames(3);
        b.Current()->Activate(0), b.Current()->Accept(), frames(2);
        CHECK(b.Current()->Options() && b.Current()->ActiveOption() == Conversation::none);
        b.Reset(), game.take();
    }

    Node act = make(Node::Actions, {{2, 1}, {1, 0}});
    act.actions = {{A::Comment, {1}}, {A::Briefing, {8}}};
    Node wait = make(Node::Delay, {{2}});
    wait.delay = 2.5f;
    game.add(6, {act, wait, make(Node::Random, {{3}, {4}}), line(3), line(4)});
    game.random = 1, b.Play(6);
    CHECK(frames(4) == "act8 " && frames(1) == "4 ");
    b.Reset(), game.speaks = false, game.take();
    game.onAct = [&](const A&) { b.Stop(6), b.Play(2); }; // it ends itself
    b.Play(6);
    CHECK(frames(4) == "act8 20 " && b.WasHeard(6));
    game.onAct = [&](const A&) { b.Reset(); };
    b.Reset(), game.speaks = false, game.take(), b.Play(6);
    CHECK(frames(4) == "act8 " && !b.IsAnyPlaying());
    game.onAct = {};

    auto call = [&](uint32_t returns, uint32_t result, std::vector<Conversation::Exit> exits, uint32_t script = 1) {
        Node n = make(Node::Call, std::move(exits));
        game.add(7, {n, line(1), line(2)});
        game.all[7]->functions = {{5, returns}}, game.all[7]->script = script;
        game.result = result, b.Play(7);
        auto said = frames(2);
        b.Reset(), game.speaks = false, game.take();
        return said;
    };
    using F = Conversation::Function;
    CHECK(call(F::Void, 0, {{2}}) == "call5 2 " && call(F::Void, 0, {}) == "call5 " && call(F::Void, 0, {{2}}, 0).empty());
    CHECK(call(F::Bool, 0xAB01, {{2, 0}, {1, 1}}) == "call5 1 " && call(F::Int, 0xAB01, {{2, 0}, {1, 1}}) == "call5 " && call(F::Int, 7, {{2, 7}}) == "call5 2 ");
    CHECK(call(5, 0, {{1}}) == "call5 (a function that returns neither a bool nor an int) ");
    game.add(7, {make(Node::Call, {{1}}), line(1)}), game.all[7]->script = 1, game.all[7]->nodes[0].function = Conversation::none, b.Play(7);
    CHECK(frames(3).empty() && !b.IsAnyPlaying());
    // Loops, unknown steps and nodes that do not exist end or wait, but never hang
    game.add(8, {make(Node::Random, {{0}})}), b.Play(8);
    CHECK(frames(5).empty() && b.IsPlaying(8));
    b.Reset(), game.add(8, {make(Node::Unknown, {{0}})}), b.Play(8);
    CHECK(frames(3) == "(Thing) " && !b.IsAnyPlaying());
    game.add(8, {line(1, {{50}})}), b.Play(8), frames(2), spoken();
    CHECK(!b.IsAnyPlaying());
    game.add(8, {}), b.Play(8), frames(3);
    CHECK(!b.IsAnyPlaying());
    b.Reset(), game.take();

    // Commentary is skipped unless the player wants it. What is only offered waits for the player
    game.add(20, {line(90, {{1}}, 0, 9), line(91, {}, 0, 9)});
    b.Play(20);
    CHECK(frames(5).empty() && b.WasHeard(20) && !b.IsAnyPlaying());
    b.OfferNext(), b.Play(20), b.Trigger();
    CHECK(frames(3).empty() && !b.Offered());
    b.Play(0x205F), game.add(21, {line(5)}), game.all[21]->number = 0x213D, b.Play(21);
    CHECK(frames(3).empty());
    game.commentary = true;
    b.Trigger(), b.OfferNext(), b.Play(20);
    CHECK(frames(3).empty() && b.Offered() == 20);
    b.Trigger();
    CHECK(frames(2) == "90 ");
    b.Trigger(); // again stops it, it can still be played
    CHECK(frames(2) == "quiet " && !b.IsAnyPlaying() && b.Offered() == 20);
    b.Trigger(), frames(2), b.Play(2); // others go first
    CHECK(frames(3) == "quiet 20 " && !b.Offered());
    b.Reset(), game.speaks = false, game.take(), b.Play(20), frames(2), b.OfferNext(), b.Play(20 + 1);
    CHECK(game.take() == "quiet ");
    CHECK(!b.IsAnyPlaying() && b.Offered() == 21);
}

static void talking() {
    // Each conversation has its own host, which all write to one log here
    struct Voice : Game {
        std::string& all;
        Voice(const Game& game, std::string& all) : Game(game), all(all) {}
        ~Voice() { all += log; }
    };
    Game world;
    auto say = [](uint32_t sound, std::vector<Conversation::Exit> exits, bool waits = true) {
        Node n = make(Node::Speech, std::move(exits));
        n.line.sound = sound, n.line.waits = waits;
        return n;
    };
    auto add = [&](uint32_t id, std::vector<Node> nodes) { world.add(id, std::move(nodes)), world.all[id]->kind = Conversation::Talk; };
    Talks t;
    std::map<uint32_t, Voice*> voices;
    std::string past;
    auto start = [&](uint32_t talk, uint32_t id, bool resumes = false) {
        auto host = std::make_unique<Voice>(world, past);
        Voice* voice = host.get();
        const auto before = t.Running().size();
        t.Start(talk, id, std::move(host), resumes);
        if (t.Running().size() != before) voices[talk] = voice;
    };
    using Over = std::vector<uint32_t>;
    auto next = [&](uint32_t talk) { voices[talk]->speaks = false; return t.Update(1); };

    // Two at once. The end is told once
    add(1, {say(10, {{1}}), say(11, {})}), add(2, {say(20, {})});
    start(101, 1), start(102, 2), start(103, 1); // the last one runs already
    CHECK(t.Update(1).empty() && t.Running() == Over({101, 102}) && voices[101]->take() == "10 " && voices[102]->take() == "20 ");
    CHECK(next(102) == Over({102}) && t.Running() == Over({101}) && t.Update(1).empty());
    next(101), t.Update(1);
    CHECK(voices[101]->take() == "11 " && next(101) == Over({101}) && t.Running().empty() && t.Update(1).empty());

    // Stopping forgets the place, leaving does not, and an end does
    auto second = [&](bool resumes) { start(101, 1, resumes), t.Update(1), next(101), t.Update(1); };
    second(false), voices[101]->take(), t.Leave(101), past.clear();
    CHECK(t.Update(1) == Over({101}) && past == "quiet ");
    start(101, 1, true), t.Update(1);
    CHECK(voices[101]->take() == "11 ");
    t.Leave(101), t.Update(1), start(101, 1), t.Update(1); // only if it resumes
    CHECK(voices[101]->take() == "10 ");
    t.Leave(101), t.Update(1), start(101, 1, true), t.Update(1), t.Stop(101), t.Update(1), start(101, 1, true), t.Update(1);
    CHECK(voices[101]->take() == "10 ");
    next(101), t.Update(1), t.Leave(101), t.Update(1), start(101, 1, true), t.Update(1);
    CHECK(voices[101]->take() == "11 " && next(101) == Over({101}));
    start(101, 1, true), t.Update(1);
    CHECK(voices[101]->take() == "10 ");
    t.Stop(101), start(101, 1); // again in the same frame
    CHECK(t.Update(1) == Over({101}) && t.Running() == Over({101}));
    t.Reset();
    CHECK(t.Running().empty() && t.Update(1).empty());
    past.clear(), start(101, 77), start(101, 6);
    world.add(6, {}), start(101, 6); // a briefing
    CHECK(t.Running().empty() && past.find("not loaded") != past.npos);

    // Lines without a wait or a sound, and what is only reported
    Node bark = say(0, {{3}}), shown = make(Node::Shown, {{2}});
    bark.line.isBark = true;
    add(3, {say(30, {{1}}, false), shown, bark, say(31, {})});
    start(103, 3);
    for (int i = 0; i < 4; ++i) t.Update(1);
    CHECK(voices[103]->take() == "30 (Thing) (a line that is chosen by its event) 31 " && t.Running().size() == 1);
    t.Reset();

    // Options that depend on something
    using O = Conversation::Option;
    auto ask = [&](std::vector<O> options, uint32_t result) {
        Node n = make(Node::Choice);
        for (auto& option : options) n.exits.push_back({uint32_t(n.exits.size()) + 1}), n.exits.back().option = option;
        std::vector<Node> nodes{n};
        for (uint32_t i = 0; i < options.size(); ++i) nodes.push_back(say(40 + i, {}));
        add(4, nodes), world.all[4]->script = 1, world.all[4]->functions = {{5, Conversation::Function::Bool}};
        world.objectives[6] = 3, world.result = result;
        t.Reset(), start(104, 4), t.Update(1);
        std::string places;
        if (auto* choosing = t.Choosing())
            for (auto* exit : *choosing->Options()) places += std::to_string(exit->option.place);
        return places;
    };
    auto option = [](uint32_t place, uint32_t condition = 0) { O o; o.place = place, o.condition = condition, o.function = 0; return o; };
    O yes = option(2, O::Fits), no = option(2, O::Fits);
    yes.queries = {{Q::Objective, {6, 0, 3}}}, no.queries = {{Q::Objective, {6, 1, 3}}};
    CHECK(ask({option(0), option(1, O::Returns)}, 0xAB01) == "01" && ask({option(0), option(1, O::Returns)}, 0xAB00) == "0");
    CHECK(ask({yes, option(3)}, 0) == "23" && ask({no, option(3)}, 0) == "3" && ask({no}, 0).empty() && t.Running().empty());
    CHECK(ask({option(0), option(4)}, 0) == "0" && voices[104]->take() == "(an option for a social augmentation) ");
    CHECK(ask({option(0), option(1, 5)}, 0).empty() && t.Running().empty());
    CHECK(ask({no, option(2), option(2)}, 0) == "22"); // the first that is offered counts, and no other
    t.Choosing()->Activate(0);
    CHECK(t.Choosing()->ActiveOption() == Conversation::none);
    t.Choosing()->Activate(2), t.Choosing()->Accept(), t.Update(1), t.Update(1);
    CHECK(!t.Choosing() && voices[104]->take() == "41 ");
    t.Reset();
}

int main() {
    layout();
    people();
    talking();
    running();
}
