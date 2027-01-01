#include "render.h"
#include "face_fixture.h"
#include "cdcResource/CharacterData.h"
#include "cdcResource/GenericSection.h"
#include "cdcSound/StreamSegments.h"
#include <cmath>
#include <functional>
#include <memory>

static bool near(float a, float b) { return std::fabs(a - b) < 1e-3f; }

template<class T> static void damaged(const std::vector<char>& good, size_t needed) {
    T out;
    for (size_t size = 0; size < needed; ++size) { // a copy of the exact size, so that a sanitizer sees reads behind it
        const std::vector<char> part(good.begin(), good.begin() + size);
        CHECK(!out.Parse(part.data(), size));
    }
    CHECK(!out.Parse(nullptr, 100));
    for (size_t at = 0; at + 4 <= good.size(); ++at) // any result is fine
        for (uint32_t value : {0u, 0xFFFFFFFFu, 0x7F800000u, 0x7FFFFFFFu, 100u}) {
            auto bad = good;
            std::memcpy(&bad[at], &value, 4);
            out.Parse(bad.data(), bad.size());
        }
}

static void archives() {
    const auto actorBytes = FaceBytes::actor(), speechBytes = FaceBytes::speech();
    FaceActor actor;
    CHECK(actor.Parse(actorBytes.data(), actorBytes.size()));
    CHECK(actor.bones.size() == 2 && actor.nodes.size() == 2 && actor.nodes[1].name == "turn" && actor.nodes[0].max == 1);
    CHECK(actor.bones[0].links.size() == 1 && actor.bones[1].links[0].node == 1 && actor.bones[0].links[0].position[2] == 3);
    auto speech = std::make_shared<FaceAnimation>();
    CHECK(speech->Parse(speechBytes.data(), speechBytes.size()));
    CHECK(speech->curves.size() == 3 && speech->start == -.5f && speech->end == 1 && speech->curves[0].keys.size() == 3);
    damaged<FaceActor>(actorBytes, actorBytes.size());
    damaged<FaceAnimation>(speechBytes, speechBytes.size() - 6 * 4); // the end is not needed

    const auto& curve = speech->curves[0];
    CHECK(curve.Get(-9) == 0 && curve.Get(-.5f) == 0 && near(curve.Get(0), .5f) && curve.Get(1) == 2 && curve.Get(9) == 2);
    CHECK(near(curve.Get(.75f), 1.5f)); // slopes of 2 on both sides are a line
    FaceAnimation::Curve bent {"", {{0, 0, 0, 0}, {2, 1, 0, 0}}};
    CHECK(near(bent.Get(1), .5f) && near(bent.Get(.5f), .15625f)); // flat at both ends
    CHECK(FaceAnimation::Curve{}.Get(1) == 0);

    std::vector<FaceBonePose> pose;
    FaceActor_GetPose(actor, {0, 0}, pose);
    constexpr float unit = 3.160599947f;
    CHECK(pose.size() == 2 && near(pose[0].position.x, -10 * unit) && near(pose[0].position.y, 20 * unit) && near(pose[1].position.z, 30 * unit));
    CHECK(pose[0].rotation.x == 0 && pose[1].rotation.z == 0);
    FaceActor_GetPose(actor, {.5f, 1}, pose);
    CHECK(near(pose[0].position.x, -10.5f * unit) && near(pose[0].position.y, 21 * unit) && near(pose[0].position.z, 31.5f * unit));
    CHECK(near(pose[1].rotation.z, 7.8539816f) && near(pose[1].position.x, -10 * unit)); // a shape with a positive w turns the long way
    auto turn = [&](float angle) { // a shape with a negative w, as all in the game
        FaceActor other = actor;
        other.bones[1].links[0].rotation = {-std::cos(angle / 2), 0, 0, -std::sin(angle / 2)};
        FaceActor_GetPose(other, {0, 1}, pose);
        return pose[1].rotation.z;
    };
    CHECK(near(turn(1.5707963f), 1.5707963f) && near(turn(-.3f), -.3f) && near(turn(.0152f), .0152f));
    CHECK(turn(.0148f) == 0 && turn(-.0148f) == 0); // too small to be a turn
    FaceActor_GetPose(actor, {}, pose); // without values it rests
    CHECK(near(pose[0].position.x, -10 * unit));

    struct Clock : FaceClock {
        float time = 0;
        bool known = true;
        bool GetTime(float& seconds) override { if (known) seconds = time; return known; }
    };
    FacePlayer player(actor);
    std::vector<float> values;
    CHECK(!player.Start(nullptr, nullptr) && !player.IsPlaying() && player.Start(speech, nullptr) && !player.Start(speech, nullptr));
    CHECK(player.starts == 1 && player.GetPosition() == -.5f);
    player.Update(.5f), player.GetValues(values);
    CHECK(values.size() == 2 && near(values[0], .5f) && values[1] == 1);
    player.Update(.75f), player.GetValues(values);
    CHECK(values[0] == 1); // at its limit
    player.Update(.3f);
    CHECK(!player.IsPlaying());
    player.GetValues(values);
    CHECK(values[0] == 0);
    auto clock = std::make_shared<Clock>();
    CHECK(player.Start(speech, clock));
    clock->time = .25f, player.Update(5);
    CHECK(player.GetPosition() == .25f);
    clock->known = false, player.Update(.1f); // goes on by itself
    CHECK(near(player.GetPosition(), .35f));
    clock->known = true, clock->time = NAN, player.Update(.1f);
    CHECK(near(player.GetPosition(), .45f));
    clock->time = 1, player.Update(0);
    CHECK(!player.IsPlaying() && clock.use_count() == 1);
    player.Start(speech, clock), player.Stop();
    CHECK(!player.IsPlaying() && player.starts == 3);
}

static void streams() {
    auto segment = [](std::vector<char>& to, uint32_t type, const std::vector<char>& data) {
        for (uint32_t v : {type, uint32_t(data.size()), 0u, 0u}) FaceBytes::add(to, v);
        to.insert(to.end(), data.begin(), data.end());
        to.resize((to.size() + 15) & ~size_t(15));
    };
    auto block = [](std::vector<char>& to, uint32_t channel, const std::string& data) {
        for (uint32_t v : {uint32_t(data.size()), channel, 0u, 0u}) FaceBytes::add(to, v);
        FaceBytes::add(to, data.data(), data.size());
    };
    std::vector<char> file(0x800), first, second, face, rest;
    const uint32_t channels = 2, hertz = 44100;
    std::memcpy(&file[0], &hertz, 4), std::memcpy(&file[12], &channels, 4);
    block(first, 0, "0123456789abcdef"), block(first, 1, "ABCDEFGHIJKLMNOP");
    block(second, 0, "ghi"), block(second, 5, "????"), block(second, 1, "Q"); // there is no channel 5
    const auto speech = FaceBytes::speech();
    FaceBytes::add(face, 1u), FaceBytes::add(face, uint32_t(speech.size()));
    face.insert(face.end(), speech.begin(), speech.begin() + 50), rest.assign(speech.begin() + 50, speech.end());
    segment(file, 0, first), segment(file, 2, face), segment(file, 1, {'x'}), segment(file, 77, {'y'}), segment(file, 0, second), segment(file, 2, rest);

    StreamSegments s;
    CHECK(s.Read(file.data(), file.size()) && s.header.hertz == 44100 && s.channels.size() == 2);
    CHECK(std::string(s.channels[0].begin(), s.channels[0].end()) == "0123456789abcdefghi");
    CHECK(std::string(s.channels[1].begin(), s.channels[1].end()) == "ABCDEFGHIJKLMNOPQ" && s.face == speech);
    for (size_t size = 0; size < file.size(); ++size) {
        if (size > sizeof(STRHEADER) + 4 && size < 0x7F0) continue;
        const std::vector<char> part(file.begin(), file.begin() + size);
        CHECK(s.Read(part.data(), size) == (size >= sizeof(STRHEADER)) && (s.face.empty() || size > 0x850));
    }
    for (size_t at = 0x800; at + 4 <= file.size(); at += 4)
        for (uint32_t value : {0xFFFFFFFFu, 0xFFFFFFF0u, 0x7FFFFFFFu, 0u}) {
            auto bad = file;
            std::memcpy(&bad[at], &value, 4);
            CHECK(s.Read(bad.data(), bad.size()));
        }
    file[12] = 13; // more channels than there can be
    CHECK(!s.Read(file.data(), file.size()) && !s.Read(nullptr, 5000));
}

// Barks and faces in the data of an object
constexpr uint32_t TUNEBYTES = 0x470, OVERRIDE = 0x470, ENTRIES = 0x480, GROUP = 0x4C0, CHILDREN = 0x4C8, LIST = 0x4E0, SINGLE = 0x500,
                   CONDITIONS = 0x520, SOUNDS = 0x538, BASEDATA = 0x550, FACE = 0x610, ARCHIVE = 0x624;

static Part character(bool overridden = true) {
    const auto actor = FaceBytes::actor();
    Part p{0, 1, std::vector<char>(ARCHIVE + actor.size())};
    auto real = [&](uint32_t at, float v) { std::memcpy(&p.bytes[at], &v, 4); };
    p.put(0, 0x53 << 16 | 9), p.put(4, 0x1234B00B);
    if (overridden) p.local(0x464, OVERRIDE), p.put(OVERRIDE, 2), p.local(OVERRIDE + 4, ENTRIES);
    else p.put(0x468, 2), p.local(0x46C, ENTRIES);
    for (uint32_t i = 0; i < 2; ++i) {
        const uint32_t at = ENTRIES + i * 0x20;
        p.put(at, 40 + i), real(at + 4, 5), real(at + 8, 3), p.bytes[at + 0x14] = char(2 - i), p.bytes[at + 0x15] = 100, p.bytes[at + 0x18] = i ? 2 : 0;
        p.local(at + 0x1C, i ? SINGLE : GROUP);
    }
    p.local(GROUP, CHILDREN), p.put(GROUP + 4, 0x02FF004C); // voice 76, any city, two children
    p.bytes[CHILDREN] = 1, p.local(CHILDREN + 4, LIST), p.bytes[CHILDREN + 8] = 3;
    real(LIST + 4, 60), p.local(LIST + 0xC, CONDITIONS), p.bytes[LIST + 0x15] = 10, p.bytes[LIST + 0x16] = 2, p.bytes[LIST + 0x18] = 3, p.local(LIST + 0x1C, SOUNDS);
    real(SINGLE + 4, 7), p.bytes[SINGLE + 0x15] = 1, p.put(SINGLE + 0x18, 900);
    p.put(CONDITIONS, 0xA5), p.put(CONDITIONS + 4, 1), p.put(CONDITIONS + 12, 0x31);
    p.put(SOUNDS, 100), p.put(SOUNDS + 4, 101);
    p.local(BASEDATA + 0xB8, FACE);
    p.local(FACE + 4, ARCHIVE), p.put(FACE + 8, uint32_t(actor.size())), p.put(FACE + 0xC, 0xABCD000E);
    std::copy(actor.begin(), actor.end(), p.bytes.begin() + ARCHIVE);
    return p;
}

static int malformed;
static void read(const Part& p, bool validBarks, bool validFace, const std::function<void(const BarkTable&, const FaceActor&)>& expect = {}) {
    GenericSection generic;
    ResolveSection* handlers[16] = {&generic};
    auto file = build({p});
    drm::Plan plan;
    CHECK(drm::decode(file.data(), file.size(), plan));
    SectionRecord record;
    CHECK(record.load<storage>(plan, file.data(), handlers, 1, [](uint32_t, ResolveSection&, uint32_t) {}));
    const auto address = reinterpret_cast<uintptr_t>(record.get(0)->base());
    BarkTable barks;
    FaceActor face;
    CHECK(readBarks(record, address, barks) == validBarks && readFace(record, address + BASEDATA, face) == validFace);
    if (!validBarks) CHECK(barks.barks.empty() && barks.nodes.empty());
    if (!validFace) CHECK(face.bones.empty());
    malformed += !validBarks || !validFace;
    if (expect) expect(barks, face);
    CHECK(readBarks(record, 0, barks) && barks.barks.empty() && !readFace(record, 0, face));
}

static void objects() {
    for (bool overridden : {true, false})
        read(character(overridden), true, true, [](const BarkTable& t, const FaceActor& face) {
            CHECK(t.barks.size() == 2 && t.barks[0].event == 40 && t.barks[0].interval == 5 && t.barks[0].commonInterval == 3);
            CHECK(t.barks[0].priority == 2 && t.barks[1].priority == 1 && t.barks[0].chance == 100);
            const auto& group = t.nodes[t.barks[0].node];
            CHECK(group.type == 0 && group.voice == 76 && group.city == -1 && group.numChildren == 2);
            const auto& list = t.nodes[group.firstChild];
            CHECK(list.type == 1 && list.interval == 60 && list.weight == 10 && list.numConditions == 2 && list.numSounds == 3);
            CHECK(t.conditions[list.firstCondition].fact == 0xA5 && t.conditions[list.firstCondition].value == 1 && t.conditions[list.firstCondition + 1].fact == 0x31);
            CHECK(t.sounds[list.firstSound] == 100 && t.sounds[list.firstSound + 1] == 101 && !t.sounds[list.firstSound + 2]);
            CHECK(t.nodes[group.firstChild + 1].type == -1);
            const auto& single = t.nodes[t.barks[1].node];
            CHECK(single.type == 2 && single.interval == 7 && single.numSounds == 1 && t.sounds[single.firstSound] == 900);
            CHECK(face.bones.size() == 2 && face.firstSegment == 14);
        });
    const uint32_t end = uint32_t(character().bytes.size());
    auto edit = [&](bool barks, bool face, const std::function<void(Part&)>& change) { Part p = character(); change(p); read(p, barks, face); };
    auto move = [](Part& p, uint32_t site, uint32_t to) {
        for (size_t i = 0; i < p.fixups[0].size(); i += 2) if (p.fixups[0][i] == site) { p.fixups[0][i + 1] = to; return; }
        CHECK(false);
    };
    for (uint32_t site : {0x464u, OVERRIDE + 4, ENTRIES + 0x1C, GROUP, CHILDREN + 4, LIST + 0xC, LIST + 0x1C, ENTRIES + 0x3C}) {
        edit(false, true, [&](Part& p) { move(p, site, (end & ~3u) - 4); }); // leaves the section
        if (site != LIST + 0x1C) edit(false, true, [&](Part& p) { move(p, site, GROUP + 2); });
    }
    edit(false, true, [&](Part& p) { move(p, CHILDREN + 4, GROUP), p.bytes[CHILDREN] = 0; }); // a circle
    edit(false, true, [](Part& p) { p.put(OVERRIDE, 0x1001); });
    edit(false, true, [](Part& p) { p.put(OVERRIDE, UINT32_MAX); });
    edit(true, true, [](Part& p) { p.put(OVERRIDE, 0); });
    edit(true, true, [](Part& p) { p.put(4, 7); }); // data of another object
    edit(true, false, [&](Part& p) { move(p, BASEDATA + 0xB8, end - 3); });
    edit(true, false, [&](Part& p) { move(p, FACE + 4, end - 100); });
    edit(true, false, [](Part& p) { p.put(FACE + 8, UINT32_MAX); });
    edit(true, false, [](Part& p) { p.bytes[ARCHIVE] = 'f'; });
    edit(true, true, [](Part& p) { p.put(FACE + 8, 0); });
    if (native) { // an offset without a relocation
        auto unlink = [](Part& p, uint32_t site) {
            auto& f = p.fixups[0];
            for (size_t i = 0; i < f.size(); i += 2) if (f[i] == site) { p.put(site, f[i + 1]); f.erase(f.begin() + i, f.begin() + i + 2); return; }
        };
        for (uint32_t site : {0x464u, OVERRIDE + 4, ENTRIES + 0x1C, GROUP, LIST + 0xC, LIST + 0x1C}) edit(false, true, [&](Part& p) { unlink(p, site); });
        for (uint32_t site : {BASEDATA + 0xB8, FACE + 4}) edit(true, false, [&](Part& p) { unlink(p, site); });
    }
    Part tiny{0, 1, std::vector<char>(BASEDATA + 0xBC)}; // no face, and nothing else
    read(tiny, true, true, [](const BarkTable& t, const FaceActor& f) { CHECK(t.barks.empty() && f.bones.empty()); });
}

static void choices() {
    using Node = BarkTable::Node;
    BarkTable t;
    auto line = [&](std::initializer_list<uint32_t> sounds, int8_t weight, float interval = 0, std::initializer_list<BarkTable::Condition> conditions = {}) {
        Node n;
        n.type = Node::List, n.weight = weight, n.interval = interval;
        n.firstSound = uint32_t(t.sounds.size()), n.numSounds = uint32_t(sounds.size());
        n.firstCondition = uint32_t(t.conditions.size()), n.numConditions = uint32_t(conditions.size());
        t.sounds.insert(t.sounds.end(), sounds), t.conditions.insert(t.conditions.end(), conditions);
        return n;
    };
    Node all, voice, city;
    all.type = voice.type = city.type = Node::Group;
    all.firstChild = 1, all.numChildren = 5;
    voice.voice = 76, voice.firstChild = 6, voice.numChildren = 1;
    city.city = 2, city.firstChild = 7, city.numChildren = 1;
    t.nodes = {all, line({10, 11, 0}, 3, 60), line({20}, 1, 60, {{1, 0}}), line({0, 5}, 100), voice, city, line({30}, 1), line({40}, 1)};
    t.nodes.push_back(line({50}, 1)), t.nodes.push_back(line({60}, 1));
    t.barks = {{1, 0, 0, 2, 100, 0}, {2, 10, 0, 1, 50, 8}, {3, 0, 10, 1, 100, 9}};

    uint32_t rolled = 0, limit = 0;
    bool conditions = true;
    auto fits = [&](const BarkTable::Condition& c) { CHECK(c.fact == 1); return conditions; };
    auto random = [&](uint32_t count) { limit = count; return std::min(rolled, count - 1); };
    const BarkTable::Bark* bark = nullptr;
    BarkHistory history;
    auto say = [&](BarkChooser& c, uint32_t event, BarkChooser::Speaker who, float now) { return c.Choose(t, event, who, history, now, fits, random, bark); };
    auto first = [&](uint32_t event, BarkChooser::Speaker who, float now) { BarkChooser c; return say(c, event, who, now); }; // of somebody else
    BarkChooser::Speaker any, other;
    other.voice = 1, other.city = 1;

    { // who fits, by weight. All others are 3 + 1 + 1 + 1
        CHECK(!first(9, any, 0) && !bark);
        CHECK(first(1, any, 0) == 10 && limit == 6 && bark == &t.barks[0]);
        rolled = 3;
        CHECK(first(1, any, 0) == 40 && limit == 3); // the first line was just heard: 20, 30, 40
        rolled = 0;
        CHECK(first(1, any, 0) == 20);
        CHECK(first(1, other, 1) == 10); // neither 30 nor 40, and both others were heard. The first of the oldest
        CHECK(first(1, other, 2) == 20 && first(1, other, 3) == 10);
        conditions = false;
        CHECK(first(1, other, 4) == 10 && limit == 100);
        conditions = true;
        CHECK(first(1, other, 100) == 10 && limit == 4);
    }
    { // The same event goes on with the line. Its last sound is repeated until it may be said from the start
        history = {};
        BarkChooser c;
        CHECK(say(c, 1, any, 0) == 10 && say(c, 1, any, 1) == 11 && say(c, 1, any, 2) == 11 && say(c, 1, any, 59) == 11);
        CHECK(limit == 100 && say(c, 1, any, 60) == 10 && limit == 6 && say(c, 1, any, 200) == 11);
        CHECK(say(c, 3, any, 201) == 60 && say(c, 1, any, 300) == 10);
        CHECK(first(1, any, 301) != 10); // only its first sound counts as the use of a line

        BarkChooser d;
        history = {};
        t.nodes[1].firstCondition = 0, t.nodes[1].numConditions = 1, conditions = true, rolled = 0;
        CHECK(say(d, 1, any, 0) == 10);
        conditions = false;
        CHECK(say(d, 1, any, 1) == 30); // it does not go on if its condition ended
        conditions = true, t.nodes[1].numConditions = 0;
    }
    { // intervals, chance and importance
        history = {};
        BarkChooser a, b;
        rolled = 50;
        CHECK(!say(a, 2, any, 0));
        rolled = 49;
        CHECK(say(a, 2, any, 0) == 50 && !say(a, 2, any, 9.9f) && say(b, 2, any, 9.9f) == 50 && say(a, 2, any, 10) == 50);
        CHECK(say(a, 3, any, 0) == 60 && !say(b, 3, any, 9) && say(b, 3, any, 10) == 60);
        BarkChooser::Speaker busy;
        busy.speaking = &t.barks[1];
        CHECK(!say(a, 1, busy, 50) && !say(a, 3, busy, 50));
        busy.speaking = &t.barks[0];
        CHECK(!say(a, 1, busy, 50) && say(a, 3, busy, 50) == 60);
    }
}

int main() {
    archives();
    streams();
    objects();
    choices();
    std::printf("%zu-bit faces passed, %d malformed objects\n", sizeof(void*) * 8, malformed);
}
