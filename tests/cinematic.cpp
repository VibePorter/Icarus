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
    void Happened(CinematicId id, uint32_t event, uint32_t frame) override {
        log += std::to_string(id.index) + ":" + std::to_string(event);
        if (event == G::CinematicFrame) log += "@" + std::to_string(frame);
        log += " ";
    }
    std::string take() { std::string r; std::swap(r, log); return r; }
};

static void running() {
    Game game;
    Cinematics c(game);
    const CinematicId one{1, 114}, two{2, 114}, sameIndex{1, 115};
    CHECK(!c.IsLoaded(one) && !c.IsPlaying(one) && !c.Length(one) && c.Time(one) == 0);
    c.Stop(one), c.Skip(one), c.Update(1);
    CHECK(game.take().empty());

    CHECK(c.Load(one) && c.Load(one) && c.IsLoaded(one) && !c.IsLoaded(sameIndex) && !c.IsPlaying(one) && c.Length(one) == 61);
    c.Update(10); // the time begins with the start
    CHECK(game.take() == "open1 ");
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
    CHECK(game.take() == "1:3 1:2 " && !c.IsLoaded(one));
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
    uint32_t reads = 0, broken = UINT32_MAX;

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
        std::vector<uint32_t> repeat(count), changes(count), data = description;
        for (size_t f = 0; f < frames.size(); ++f) {
            const size_t start = data.size();
            data.push_back(0), data.push_back(uint32_t(f));
            for (uint32_t c = 0; c < count; ++c) {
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

    // One without a size is ignored
    for (auto& frame : f.frames) frame[File::A] = 0;
    f.build();
    CHECK(f.open(s));
    s.Place(s.anchors[0], {{0, 0, 0}, {100, 200, 300}});
    CHECK(s.View(0, v) && at(v, 10, 5, 0));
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
}

int main() {
    running();
    camera();
    place();
    malformed();
    ids();
}
