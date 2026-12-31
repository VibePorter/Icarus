#include "cdcResource/SequencerData.h"
#include "game/Cinematic.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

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

static void header() {
    char file[CinematicHeader::bytes] = {};
    const uint32_t words[] = {1, 0x100, 0, 0, 0x43494E45, 13, 100, 61};
    std::memcpy(file + 0x800, words, sizeof(words));
    CinematicHeader h;
    CHECK(h.Read(file, sizeof(file)) && h.frames == 61);
    CHECK(!h.Read(file, sizeof(file) - 1) && !h.frames && !h.Read(nullptr, 0));
    for (uint32_t word : {0, 1, 4, 5, 7}) {
        char bad[sizeof(file)];
        std::memcpy(bad, file, sizeof(file));
        std::memset(bad + 0x800 + word * 4, 0, 4);
        CHECK(!h.Read(bad, sizeof(bad)));
    }
}

int main() {
    running();
    header();
}
