#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <limits>
#include "game/LightAnimation.h"

#define CHECK(x) do { if (!(x)) { std::fprintf(stderr, "line %d: %s\n", __LINE__, #x); std::exit(1); } } while (0)

using namespace dtp;

static bool near(float a, float b) { return std::abs(a - b) < 1e-3f; }

int main() {
    constexpr float nan = std::numeric_limits<float>::quiet_NaN(), infinite = std::numeric_limits<float>::infinity();
    // red, then green twice as large, then dark
    const LightColors::Key keys[] {{0, 1, {0xFF0000FF, 1}}, {.5f, 2, {0xFF00FF00, .5f}}, {.75f, 1, {0xFF000000, 1}}};
    const LightColors colors {2, 3, keys};
    LightPlayback play {};
    play.speed = 1;
    auto red = [&](float ms) { return LIGHT_Color(colors, play, ms).color[0]; };
    auto green = [&](float ms) { return LIGHT_Color(colors, play, ms).color[1]; };
    CHECK(red(0) == 1 && red(-5) == 1 && near(red(500), .5f) && near(green(500), .25f) && near(green(1000), .5f));
    CHECK(near(LIGHT_Color(colors, play, 500).scale, 1.5f) && LIGHT_Color(colors, play, 1500).IsDark() && !LIGHT_Color(colors, play, 1400).IsDark());
    CHECK(LIGHT_Color(colors, play, 9000).IsDark()); // stays at the last one
    play.loops = 1;
    CHECK(near(red(2500), .5f) && red(2000) == 1 && LIGHT_Color(colors, play, 1900).IsDark());
    play.speed = 2;
    CHECK(near(red(250), .5f) && near(red(1250), .5f));
    play.offset = .25f; // seconds
    CHECK(near(red(0), .5f));
    play.offsetIsFraction = 1;
    CHECK(near(red(0), .5f)); // of one second here, as it is twice as fast
    play.speed = 1;
    CHECK(near(red(0), .5f));
    play = {};
    play.speed = 1;
    play.blend = LightPlayback::KeyBefore;
    CHECK(red(999) == 1 && red(1001) == 0);
    play.blend = LightPlayback::NextKey;
    CHECK(red(0) == 1 && red(1) == 0 && near(green(1), .5f));

    for (float speed : {0.f, nan, infinite, -1.f}) // whatever comes out, no key outside is read
        for (float ms : {0.f, 700.f, nan, infinite, -infinite})
            for (uint8_t loops : {0, 1})
                for (uint32_t blend : {0u, 1u, 2u, 77u}) {
                    LightPlayback odd {0, loops, {}, blend, speed, loops, {}, ms};
                    LIGHT_Color(colors, odd, ms);
                }
    const LightColor none = LIGHT_Color({1, 0, nullptr}, play, 5);
    CHECK(none.color[0] == 1 && none.color[3] == 1 && none.scale == 1 && !none.IsDark());
    CHECK((LightColor {{1, 1, 1, 1}, 0}.IsDark()) && !(LightColor {{0, 0, .001f, 0}, 1}.IsDark()));

    // Half a turn about z, then the other half
    const LightRotations::Key turns[] {{0, 0, {0, 0, 1}}, {.5f, 180, {0, 0, 2}}, {1, 180, {0, 0, 1}}};
    const LightRotations rotations {4, 3, turns};
    play = {};
    play.speed = 1;
    auto x = [&](float ms) { const cdc::Matrix m = LIGHT_Matrix(LIGHT_Rotation(rotations, play, ms)); return cdc::Vector {m.m[0][0], m.m[0][1], m.m[0][2]}; };
    CHECK(near(x(0).x, 1) && near(x(1000).y, 1) && near(x(1000).x, 0) && std::abs(x(2000).x + 1) < 2e-3f && std::abs(x(3000).y + 1) < 3e-3f && std::abs(x(4000).x - 1) < 1e-2f);
    const LightRotations::Key still[] {{0, 90, {0, 0, 1}}, {1, 90, {0, 0, 0}}}; // without an axis nothing is turned
    const cdc::Quat q = LIGHT_Rotation({1, 2, still}, play, 5000);
    CHECK(q.w == 1 && q.z == 0);
    CHECK(LIGHT_Rotation({1, 0, nullptr}, play, 0).w == 1);

    LightState state;
    CHECK(state.color.enabled && state.rotation.enabled && !state.color.playback);
    LightAnimations given {};
    given.colors = 7, given.rotations = 8, given.color.speed = 3, given.rotation.speed = 4;
    state.Do(LightCommand::StopColor, nullptr, 10);
    CHECK(!state.color.enabled && state.rotation.enabled && state.color.start == 0);
    state.Do(LightCommand::ReplaceColor, &given, 20); // does not switch it on
    CHECK(!state.color.enabled && state.color.start == 20 && state.color.animation == 7 && state.color.playback->speed == 3 && !state.rotation.animation);
    state.Do(LightCommand::StartColor, nullptr, 30);
    CHECK(state.color.enabled && state.color.start == 30 && state.color.animation == 7);
    state.Do(LightCommand::StopRotation, nullptr, 40);
    CHECK(!state.rotation.enabled && state.color.enabled);
    state.Do(LightCommand::ReplaceRotation, &given, 50);
    CHECK(state.rotation.animation == 8 && state.rotation.playback->speed == 4 && state.rotation.start == 50);
    state.Do(LightCommand::StartRotation, nullptr, 60);
    state.Do(LightCommand::ReplaceColor, nullptr, 70); // nothing to replace it with
    CHECK(state.rotation.enabled && state.rotation.start == 60 && state.color.start == 30);
    std::puts("Lights passed");
}
