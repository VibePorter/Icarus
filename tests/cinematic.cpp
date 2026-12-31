#include "cdcResource/SequencerData.h"
#include "game/Cinematic.h"
#include "game/CinematicStream.h"
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

#define CHECK(x) do { if (!(x)) { std::fprintf(stderr, "line %d: %s\n", __LINE__, #x); std::abort(); } } while (0)

using G = cdc::SequencerGraph;

struct Game : CinematicHost {
    std::string log;
    bool unit = true;
    bool Open(CinematicId id, uint32_t& frames) override {
        log += "open" + std::to_string(id.index) + " ";
        frames = id.index == 9 ? 0 : 61; // two seconds
        return id.index != 8;
    }
    void Started(CinematicId) override { log += "start "; }
    bool UnitLoaded(uint16_t) override { return unit; }
    void Keep(CinematicId id) override { log += "keep" + std::to_string(id.index) + " "; }
    void Release(CinematicId id, uint32_t instance) override { log += "release" + std::to_string(id.index) + ":" + std::to_string(instance) + " "; }
    void Happened(CinematicId id, uint32_t event, uint32_t frame) override {
        log += std::to_string(id.index) + ":" + std::to_string(event);
        if (event == G::CinematicFrame) log += "@" + std::to_string(frame);
        log += " ";
    }
    float sound = -1; // no sound
    bool SoundTime(CinematicId, float& seconds) override { seconds = sound; return sound >= 0; }
    std::string take() { std::string r; std::swap(r, log); return r; }
};

static void running() {
    Game game;
    Cinematics c(game);
    const CinematicId one{1, 114}, two{2, 114}, sameIndex{1, 115};
    CHECK(!c.IsLoaded(one) && !c.IsPlaying(one) && !c.Length(one) && c.Time(one) == 0);
    c.Stop(one), c.Skip(one), c.Keep(one), c.Release(one, 5), c.Update(1);
    CHECK(game.take().empty());

    CHECK(c.Load(one) && c.Load(one) && c.IsLoaded(one) && !c.IsLoaded(sameIndex) && !c.IsPlaying(one) && c.Length(one) == 61);
    c.Update(10); // the time begins with the start
    c.Keep(one), c.Release(one, 5), c.Keep(sameIndex);
    CHECK(game.take() == "open1 keep1 release1:5 ");
    CHECK(c.Start(one) && c.Start(one) && !c.IsPlaying(one));
    CHECK(game.take() == "start ");
    c.Update(.5f); // the first update shows the first frame
    CHECK(game.take() == "1:0 1:1@1 " && c.IsPlaying(one) && c.Time(one) == 0);
    c.Update(.5f);
    CHECK(game.take() == "1:1@16 " && c.Time(one) == 15);
    c.Update(0);
    CHECK(game.take() == "1:1@16 ");
    c.Update(1.5f); // the last one comes even if the time is over
    CHECK(game.take() == "1:1@60 " && c.IsPlaying(one));
    c.Update(.01f);
    CHECK(game.take() == "1:2 " && !c.IsLoaded(one));
    c.Update(1);
    CHECK(game.take().empty());

    // Loaded by the start, and again after the end
    CHECK(c.Start(one));
    c.Update(0);
    CHECK(game.take() == "open1 start 1:0 1:1@1 ");
    c.Skip(one);
    CHECK(game.take() == "1:3 " && c.IsLoaded(one) && !c.IsPlaying(one));
    c.Skip(one), c.Update(.1f); // graphs react before the end
    CHECK(game.take().empty() && c.IsLoaded(one));
    c.Update(.1f);
    CHECK(game.take() == "1:2 " && !c.IsLoaded(one));
    c.Start(one), c.Update(0), c.Skip(one), game.take();
    CHECK(c.Start(one) && game.take() == "1:2 open1 start "); // from the beginning
    c.Update(0);
    CHECK(game.take() == "1:0 1:1@1 " && c.IsPlaying(one));
    c.Stop(one), game.take();
    c.Start(one), c.Stop(one); // before its first frame
    CHECK(game.take() == "open1 start ");
    c.Start(one), c.Update(0), game.take(), c.Stop(one);
    CHECK(game.take() == "1:2 ");

    // Side by side. One that ends does not disturb the others
    c.Start(one), c.Update(0), c.Start(two), c.Update(0), c.Update(1), c.Update(1), game.take();
    c.Update(0);
    CHECK(game.take() == "1:2 2:2 ");
    c.Start(one), c.Update(0), c.Update(1), c.Start(two), c.Update(1), game.take(), c.Update(0);
    CHECK(game.take() == "1:2 2:1@1 ");
    c.Reset(), game.take();

    // Missing, empty, and too many
    CHECK(!c.Load({8, 1}) && !c.Start({8, 1}) && !c.Load({9, 1}) && !c.IsLoaded({9, 1}));
    game.take();
    for (uint32_t i = 10; i < 18; ++i) CHECK(c.Load({i, 1}));
    CHECK(!c.Start(one));

    // Without their level only those that play stay
    c.Start({12, 1}), game.unit = false, c.Update(0);
    CHECK(c.IsPlaying({12, 1}) && !c.IsLoaded({10, 1}) && !c.IsLoaded({17, 1}) && c.Load(one));
}

// A file with an anchor, somebody with one bone, two cameras and an event
struct File : CinematicSource {
    static constexpr uint32_t A = 0, P = 9, C = 26, D = 43, E = 59, count = 60;
    std::vector<uint32_t> description;
    std::vector<std::vector<float>> frames; // the values of all channels
    std::string bytes;
    uint32_t channels = count, reads = 0, broken = UINT32_MAX;

    static uint32_t word(float f) { uint32_t w; std::memcpy(&w, &f, 4); return w; }
    File(int n = 4) {
        description = {0x43494E45, 13, 0, uint32_t(n)};
        description.resize(20); // name
        for (uint32_t w : {0u, 1u, 0u, 1u, A, 1u, 2u, 0u, 1u, P}) description.push_back(w);
        description.resize(description.size() + 16); // matrix
        for (uint32_t w : {0u, 0u, 0u, 0u, 2u, C, 1u, D, 0u, 0u, 1u, 7u, E, 0u}) description.push_back(w);
        description.resize(description.size() + 7);
        description[2] = uint32_t(description.size() * 4 - 8);
        for (int f = 0; f < n; ++f) {
            std::vector<float> v(count);
            for (uint32_t base : {A, C, D}) v[base] = v[base + 1] = v[base + 2] = 1;
            for (uint32_t base : {C, D}) v[base + 3] = 1.57079633f, v[base + 9] = 1.2f; // it looks along y
            v[C + 10] = 4;
            v[C + 6] = 100.f * f;
            v[D + 7] = 7;
            frames.push_back(v);
        }
    }
    void segment(uint32_t type, const std::vector<uint32_t>& words) {
        const uint32_t head[4] = {type, uint32_t(words.size() * 4)};
        bytes.append(reinterpret_cast<const char*>(head), 16);
        bytes.append(reinterpret_cast<const char*>(words.data()), words.size() * 4);
        bytes.resize((bytes.size() + 15) & ~size_t(15));
    }
    void build() {
        bytes.assign(0x800, '\0');
        std::vector<uint32_t> repeat(channels), changes(channels), data = description;
        for (size_t f = 0; f < frames.size(); ++f) {
            const size_t start = data.size();
            data.push_back(0), data.push_back(uint32_t(f));
            for (uint32_t c = 0; c < channels; ++c) {
                if (!repeat[c]) { // as long as it keeps changing, or stays the same
                    size_t end = f + 1;
                    changes[c] = end < frames.size() && frames[end][c] != frames[f][c];
                    while (end < frames.size() && (frames[end][c] != frames[end - 1][c]) == bool(changes[c])) ++end;
                    repeat[c] = uint32_t(end - f);
                    data.push_back(changes[c] << 28 | repeat[c]);
                    data.push_back(word(frames[f][c]));
                } else if (changes[c]) {
                    data.push_back(word(frames[f][c]));
                }
                --repeat[c];
            }
            data.push_back(0); // text
            data[start] = uint32_t((data.size() - start - 1) * 4);
            segment(1, data);
            segment(0, std::vector<uint32_t>(50, 1)); // sound
            data.clear();
        }
        segment(1, {8, UINT32_MAX});
    }
    bool Read(uint32_t offset, char *data, uint32_t size) override {
        CHECK(offset <= bytes.size() && size <= bytes.size() - offset);
        if (++reads > broken) return false;
        std::memcpy(data, bytes.data() + offset, size);
        return true;
    }
    bool open(CinematicStream& s) { return s.Open(*this, uint32_t(bytes.size())); }
};

static void sound() {
    Game game;
    Cinematics c(game);
    const CinematicId one{1, 114};
    auto time = [&] { return c.Time(one) / Cinematics::framesPerSecond; };
    auto close = [](float a, float b) { return std::fabs(a - b) < 1e-4f; };
    game.sound = 0;
    CHECK(c.Start(one));
    c.Update(.5f);
    CHECK(time() == 0);
    game.sound = .52f; // a small difference is made up for slowly
    c.Update(.5f);
    CHECK(close(time(), .502f));
    game.sound = .8f; // a large one at once
    c.Update(.02f);
    CHECK(close(time(), .8f));
    game.sound = .2f; // the time never goes back, it waits
    c.Update(.02f);
    CHECK(close(time(), .8f));
    game.sound = .82f;
    c.Update(.02f);
    CHECK(close(time(), .82f));
    game.sound = -1; // over before the picture
    c.Update(.5f);
    CHECK(close(time(), 1.32f) && c.IsPlaying(one));
    game.take();
    c.Update(1), c.Update(1);
    CHECK(game.take() == "1:1@60 1:2 " && !c.IsPlaying(one));
}

static bool near(float a, float b) { return std::fabs(a - b) < 1e-3f; }
static bool at(const CinematicView& v, float x, float y, float z) { return near(v.position.x, x) && near(v.position.y, y) && near(v.position.z, z); }
// Which way is right, up or forward
static bool axis(const CinematicView& v, int i, float x, float y, float z) { return near(v.matrix.m[0][i], x) && near(v.matrix.m[1][i], y) && near(v.matrix.m[2][i], z); }

static void camera() {
    File f(5);
    f.frames[3][File::C + 10] = 5; // it jumps to the fourth
    f.frames[3][File::C + 6] = f.frames[4][File::C + 6] = 1000;
    f.frames[4][File::C + 10] = 0, f.frames[4][File::D + 10] = 4;
    f.frames[2][File::C + 5] = 1.57079633f; // to the left
    f.build();
    CinematicStream s;
    CinematicView v;
    CHECK(!s.View(0, v) && f.open(s) && s.frames == 5);
    CHECK(s.anchors.size() == 1 && s.anchors[0].object == 1 && s.actors.size() == 1 && s.actors[0].object == 2 && s.actors[0].bones == 1 && s.cameras.size() == 2);

    CHECK(s.Advance(1) && s.View(0, v) && at(v, 0, 0, 0));
    CHECK(axis(v, 0, 1, 0, 0) && axis(v, 1, 0, 0, 1) && axis(v, 2, 0, 1, 0) && near(v.fov, 1.2f));
    CHECK(s.View(.25f, v) && at(v, 25, 0, 0) && near(v.matrix.m[3][0], -25));
    CHECK(s.Advance(2) && s.Advance(1) && s.View(.5f, v) && at(v, 150, 0, 0)); // not back
    const float h = std::sqrt(.5f);
    CHECK(axis(v, 2, -h, h, 0) && axis(v, 0, h, h, 0) && axis(v, 1, 0, 0, 1));
    CHECK(s.Advance(3) && s.View(.4f, v) && at(v, 200, 0, 0) && axis(v, 2, -1, 0, 0));
    CHECK(s.View(.5f, v) && at(v, 1000, 0, 0) && axis(v, 2, 0, 1, 0));
    CHECK(s.Advance(4) && s.View(0, v) && at(v, 1000, 0, 0));
    CHECK(s.Advance(100) && s.View(0, v) && at(v, 1000, 0, 0)); // the last one is only a target

    // The same in one step, and another camera from the start
    CHECK(f.open(s) && s.Advance(4) && s.View(0, v) && at(v, 1000, 0, 0));
    File g;
    for (auto& frame : g.frames) frame[File::C + 10] = 0, frame[File::D + 10] = 4;
    g.build();
    CHECK(g.open(s) && s.View(0, v) && at(v, 0, 7, 0));

    v.fov = 1.57079633f;
    CHECK(near(v.VerticalFov(1), 1.57079633f) && near(v.VerticalFov(16.f / 9), 2 * std::atan(9.f / 16)) && v.VerticalFov(3) == v.VerticalFov(16.f / 9));

    // The short way between angles that are nearly a full turn apart
    File w;
    w.frames[0][File::C + 5] = 3.1f, w.frames[1][File::C + 5] = -3.1f;
    w.build();
    CHECK(w.open(s) && s.Advance(1) && s.View(.5f, v) && axis(v, 2, 0, -1, 0));
}

static void place() {
    File f;
    for (auto& frame : f.frames) frame[File::A + 6] = 10, frame[File::A + 5] = 1.57079633f, frame[File::C + 6] = 10, frame[File::C + 7] = 5;
    f.build();
    CinematicStream s;
    CinematicView v;
    CHECK(f.open(s) && s.Advance(1) && s.View(0, v) && at(v, 10, 5, 0));
    // Five along the x axis of the anchor
    s.Place(s.anchors[0], {{0, 0, 0}, {100, 200, 300}});
    CHECK(s.View(0, v) && at(v, 105, 200, 300) && axis(v, 2, 1, 0, 0));
    s.Place(s.anchors[0], {{0, 0, 1.57079633f}, {100, 200, 300}});
    CHECK(s.Advance(2) && s.View(0, v) && at(v, 100, 205, 300) && axis(v, 2, 0, 1, 0));

    // Its scale is ignored
    for (float scale : {0.f, 16.f}) {
        for (auto& frame : f.frames) frame[File::A] = frame[File::A + 1] = frame[File::A + 2] = scale;
        f.build();
        CHECK(f.open(s));
        s.Place(s.anchors[0], {{0, 0, 0}, {100, 200, 300}});
        CHECK(s.View(0, v) && at(v, 105, 200, 300));
    }
}

// Somebody with several bones, in a file without anything else but an anchor
struct People : File {
    static constexpr uint32_t bones = 4, count = 9 + 3 + 14 * bones;
    static uint32_t bone(uint32_t i) { return 12 + 14 * i; }
    People(int n = 3, bool hasEnd = true) {
        description = {0x43494E45, 13, 0, uint32_t(n)};
        description.resize(20);
        for (uint32_t w : {0u, 1u, 0u, 1u, 0u, 1u, 2u, uint32_t(-1), bones, 9u}) description.push_back(w);
        for (uint32_t b = 0; b < bones; ++b)
            for (int i = 0; i < 16; ++i) // the second is turned about z, and has an offset that isn't used
                description.push_back(word(b == 1 ? (i == 1 || i == 10 || i == 15 ? 1.f : i == 4 ? -1.f : i == 12 ? 50.f : 0.f) : i % 5 == 0));
        for (uint32_t w : {0u, 0u, 0u, 0u, 0u, 0u, 0u, 0u}) description.push_back(w);
        description[2] = uint32_t(description.size() * 4 - 8);
        if (hasEnd) {
            for (float f : {10.f, 0.f, 0.f, 0.f, 0.f, .5f}) description.push_back(word(f));
            description.push_back(0);
            description[2] += 28;
        }
        frames.clear();
        for (int f = 0; f < n; ++f) {
            std::vector<float> v(count);
            v[0] = v[1] = v[2] = v[10] = 1;
            v[11] = 4;
            for (uint32_t b = 0; b < bones; ++b) v[bone(b)] = v[bone(b) + 1] = v[bone(b) + 2] = 1;
            v[bone(0) + 6] = 10.f * f;
            v[bone(1) + 8] = v[bone(2) + 8] = v[bone(3) + 8] = 5;
            frames.push_back(v);
        }
        channels = count;
    }
};

static bool at(const cdc::Matrix& m, float x, float y, float z) { return near(m.m[3][0], x) && near(m.m[3][1], y) && near(m.m[3][2], z); }

static void people() {
    const std::vector<CinematicBone> chain {{0, -1, {}}, {1, 0, {}}, {2, 1, {}}, {3, 2, {}}};
    cdc::Matrix m[5];
    People f;
    f.build();
    CinematicStream s;
    CHECK(!s.Pose({0, -1, 4, 0, {}}, 0, chain, m) && f.open(s) && s.actors.size() == 1);
    const auto& actor = s.actors[0];
    CHECK(actor.object == 2 && actor.section == -1 && actor.bones == 4 && actor.bind.size() == 4 && actor.hasEnd && s.IsShown(actor));
    CHECK(s.Advance(1) && s.Pose(actor, .5f, chain, m));
    CHECK(at(m[0], 5, 0, 0) && at(m[1], 5, 0, 5) && at(m[2], 5, 0, 10) && at(m[3], 5, 0, 15));
    CHECK(near(m[1].m[0][1], -1) && near(m[1].m[1][0], 1) && near(m[2].m[0][0], 1)); // the matrix in the file is not inherited

    // A model with another order, a segment that the file doesn't have and one after it
    CHECK(s.Pose(actor, 0, {{0, -1, {}}, {2, 0, {}}, {1, 0, {}}, {-1, 2, {3, 0, 1}}, {-1, 3, {1, 0, 0}}}, m));
    CHECK(at(m[1], 0, 0, 5) && at(m[2], 0, 0, 5) && at(m[3], 0, -3, 6) && at(m[4], 0, -4, 6) && near(m[3].m[0][1], -1));

    // The next joint is at (3, 0, 5) from the turned bone, which is (0, 3, 5) in the model at rest.
    // The skin of the model has to follow it there
    People joint;
    for (auto& frame : joint.frames) frame[People::bone(2) + 6] = 3, frame[People::bone(1) + 3] = .7f;
    joint.build();
    CinematicStream t;
    CHECK(joint.open(t) && t.Pose(t.actors[0], 0, chain, m));
    for (int row = 0; row < 3; ++row)
        CHECK(near(m[1].m[1][row] * 3 + m[1].m[2][row] * 5 + m[1].m[3][row], m[2].m[3][row]));

    // Not usable
    m[0].m[3][0] = 77;
    for (const auto& bones : {std::vector<CinematicBone>{}, {{-1, -1, {}}}, {{0, 0, {}}}, {{0, -1, {}}, {4, 0, {}}}, {{0, -1, {}}, {1, 1, {}}}, {{0, -1, {}}, {-1, -1, {}}}})
        CHECK(!s.Pose(actor, 0, bones, m) && m[0].m[3][0] == 77);

    // The place in the level turns everything
    CinematicPlace place;
    s.Place(s.anchors[0], {{0, 0, 1.57079633f}, {100, 200, 300}});
    CHECK(s.Pose(actor, 1, chain, m) && at(m[0], 100, 210, 300) && at(m[3], 100, 210, 315));
    CHECK(s.Where(actor, 1, place) && near(place.position[1], 210) && near(place.rotation[2], 1.57079633f) && near(place.rotation[0], 0));
    const CinematicPlace anchor {{0, 0, 1.57079633f}, {100, 200, 300}};
    CHECK(s.End(actor, &anchor, place) && near(place.position[0], 100) && near(place.position[1], 210) && near(place.rotation[2], 2.07079633f));
    CHECK(s.End(actor, nullptr, place) && near(place.position[0], 10) && near(place.rotation[2], .5f));

    // Scale: of all after a bone, or without that of the parent. The third follows the first
    People g;
    for (auto& frame : g.frames) {
        frame[11] = 0;
        for (int i = 0; i < 3; ++i) frame[People::bone(1) + i] = 2;
        frame[People::bone(2) + 9] = 1;
        frame[People::bone(3) + 9] = 2;
    }
    g.build();
    CHECK(g.open(s) && !s.IsShown(s.actors[0]) && s.Pose(s.actors[0], 0, chain, m));
    CHECK(near(m[1].m[0][1], -2) && near(m[2].m[0][0], 1) && at(m[2], 0, 0, 15) && near(m[3].m[0][0], 1) && at(m[3], 0, 0, 5));
    for (auto& frame : g.frames) frame[People::bone(2) + 9] = 0;
    g.build();
    CHECK(g.open(s) && s.Pose(s.actors[0], 0, chain, m) && near(m[2].m[0][0], 2) && at(m[2], 0, 0, 15));

    // An object of the level that is turned about several axes, in the order of the engine
    float angles[4] {.4f, -.7f, 1.9f, 0};
    cdc::Matrix turned;
    turned.Build_XYZOrder(angles);
    s.Place(s.anchors[0], {{angles[0], angles[1], angles[2]}, {1, 2, 3}});
    CHECK(s.Pose(s.actors[0], 0, chain, m) && at(m[0], 1, 2, 3));
    for (int i = 0; i < 9; ++i) CHECK(near(m[0].m[i / 3][i % 3], turned.m[i / 3][i % 3]));
    for (float y : {-1.57079633f, -1.f, 0.f, 1.2f, 1.57079633f})
        for (float x : {-3.f, 0.f, .3f, 2.f})
            for (float z : {-2.f, 0.f, 3.f}) {
                float from[4] {x, y, z, 0};
                cdc::Matrix a, b;
                a.Build_XYZOrder(from);
                CinematicPlace found = CinematicPlaceOf(a);
                float to[4] {found.rotation[0], found.rotation[1], found.rotation[2], 0};
                b.Build_XYZOrder(to);
                for (int i = 0; i < 9; ++i) CHECK(near(a.m[i / 3][i % 3], b.m[i / 3][i % 3]));
            }

    People old(3, false); // some files end before that
    old.build();
    CHECK(old.open(s) && !s.actors[0].hasEnd && !s.End(s.actors[0], nullptr, place));

    const std::string good = f.bytes;
    for (size_t at = 0x800; at + 4 <= good.size(); at += 4)
        for (uint32_t value : {0u, 1u, 0x7FFFFFFFu, 0xFFFFFFFFu, 0x10000000u, 0x7FC00000u}) {
            f.bytes = good;
            std::memcpy(&f.bytes[at], &value, 4);
            if (!f.open(s)) continue;
            s.Advance(2);
            for (auto& any : s.actors) s.Pose(any, .5f, chain, m), s.IsShown(any), s.Where(any, 1, place), s.End(any, nullptr, place);
        }
}

static void malformed() {
    File f;
    f.build();
    CinematicStream s;
    CinematicView v;
    const std::string good = f.bytes;
    CHECK(!s.Open(f, 0) && !s.Open(f, 0x800) && !s.Open(f, 0x810));
    // Any end leaves the frames before it
    for (uint32_t size = 0x800; size < good.size(); size += 4)
        if (s.Open(f, size)) { s.Advance(3); CHECK(s.View(0, v) && v.position.x <= 200); }
    // Any wrong word is refused or harmless
    for (size_t at = 0x800; at + 4 <= good.size(); at += 4)
        for (uint32_t value : {0u, 1u, 0x7FFFFFFFu, 0xFFFFFFFFu, 0x10000000u, 0x7FC00000u}) {
            f.bytes = good;
            std::memcpy(&f.bytes[at], &value, 4);
            if (f.open(s)) s.Advance(3), s.View(.5f, v);
        }
    f.bytes = good;
    for (uint32_t word : {0, 1, 3}) { // magic, version, number of frames
        std::memset(&f.bytes[0x810 + word * 4], 0, 4);
        CHECK(!f.open(s));
        f.bytes = good;
    }
    f.reads = 0, f.broken = 0;
    CHECK(!f.open(s) && !s.Advance(1));

    // Read in parts
    File big(400);
    for (size_t i = 0; i < big.frames.size(); ++i)
        for (uint32_t c = File::P; c < File::C; ++c) big.frames[i][c] = float(i + c);
    big.build();
    big.bytes.resize(big.bytes.size() + 0x40000);
    CHECK(big.open(s) && s.Advance(398) && s.View(0, v) && at(v, 39700, 0, 0));
    big.reads = 0, big.broken = 1; // the second read fails
    CHECK(big.open(s));
    for (uint32_t i = 1; i < 399 && s.Advance(i); ++i);
    CHECK(s.View(0, v));
}

static void ids() {
    std::vector<uint32_t> list;
    CHECK(CinematicIds({0x80D5, 16, 114, 20447, 22451, 99}, list) && (list == std::vector<uint32_t>{114, 20447, 22451}));
    CHECK(!CinematicIds({}, list) && !CinematicIds({1, 0, 5}, list) && !CinematicIds({1, 6, 5}, list) && !CinematicIds({1, 12, 5}, list) && CinematicIds({1, 4}, list) && list.empty());
    std::vector<std::vector<uint32_t>> bones;
    CHECK(CinematicBoneIds({1, 8, 114, 2, 3, 1, 2, 9, 1, 1, 77}, bones) && (bones == std::vector<std::vector<uint32_t>>{{1, 2, 9}, {1}}));
    CHECK(CinematicBoneIds({1, 8, 114, 0}, bones) && bones.empty());
    CHECK(!CinematicBoneIds({1, 8, 114}, bones) && !CinematicBoneIds({1, 8, 114, 2, 1, 1}, bones) && bones.empty());
    CHECK(!CinematicBoneIds({1, 8, 114, 1, 2, 1}, bones) && !CinematicBoneIds({1, 8, 114, UINT32_MAX, 1, 1}, bones) && !CinematicBoneIds({1, 8, 114, 1, UINT32_MAX, 1}, bones));
}

int main() {
    sound();
    running();
    camera();
    place();
    people();
    malformed();
    ids();
}
