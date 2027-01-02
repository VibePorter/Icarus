#include "game/Actor/Cover.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <limits>

#define CHECK(x) do { if (!(x)) { std::fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #x); std::abort(); } } while (0)

// Lines to take cover at, which somebody finds by standing and looking near them. Called from movement.cpp
using cdc::Vector;
using dtp::Markup;

static bool near(const Vector& a, float x, float y, float z) {
    return std::fabs(a.x - x) < 0.01f && std::fabs(a.y - y) < 0.01f && std::fabs(a.z - z) < 0.01f;
}
static CoverLine line(std::vector<Vector> points) { return {std::move(points)}; }

static void points() {
    const Markup::Point points[] {{{1, 2, 3}, {}}, {{11, 2, 3}, {}}, {{11, 12, 3}, {}}};
    Markup markup {{{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}, {100, 200, 300, 1}}, 0, 0, 0, Markup::Cover, {}, 3, points};
    CoverLine out;
    CHECK(COVER_Line(markup, out) && out.points.size() == 3 && near(out.points[1], 111, 202, 303));
    CHECK(near(out.Normal(0), 0, -1, 0) && near(out.Normal(1), 1, 0, 0) && near(out.Normal(2), 0, 0, 0));
    markup.matrix[0][0] = -1; // mirrored: the other way round, so that the same side stays free
    CHECK(COVER_Line(markup, out) && near(out.points[2], 99, 202, 303) && near(out.points[0], 89, 212, 303));
    CHECK(near(out.Normal(0), -1, 0, 0) && near(out.Normal(1), 0, -1, 0));
    markup.matrix[3][1] = std::numeric_limits<float>::quiet_NaN();
    CHECK(!COVER_Line(markup, out) && out.points.empty());
    markup.matrix[3][1] = 0;
    markup.kind = 9;
    CHECK(!COVER_Line(markup, out));
    markup.kind = Markup::Cover, markup.numPoints = 1;
    CHECK(!COVER_Line(markup, out));
    markup.numPoints = 3, markup.points = nullptr;
    CHECK(!COVER_Line(markup, out));
}

static void places() {
    const Vector a {0, 0, 0}, b {1000, 0, 100}, normal {0, -1, 0};
    CHECK(near(COVER_Place({500, -300, 7}, a, b, normal, 126, 126, true, 3), 500, -126, 50));
    CHECK(near(COVER_Place({500, -300, 7}, a, b, normal, 126, 126, false, 3), 500, -126, 7));
    CHECK(near(COVER_Place({-500, -300, 0}, a, b, normal, 126, 0, false, 3), 126, 0, 0));
    CHECK(near(COVER_Place({5000, -300, 0}, a, b, normal, 126, 0, false, 3), 874, 0, 0));
    CHECK(near(COVER_Place({5000, 0, 0}, a, b, normal, 5000, 0, false, 3), 500, 0, 0)); // too short for both margins
    CHECK(near(COVER_Place({500, -127, 7}, a, b, normal, 126, 126, false, 3), 500, -127, 7)); // as good as there
    CHECK(near(COVER_Place({5, 5, 5}, a, a, normal, 126, 0, false, 3), 0, 0, 5)); // no length
}

// The free side of a line from left to right is below it, so somebody there looks up (+y)
static CoverView from(float x, float y, float lookX = 0, float lookY = 1) { return {{x, y, 0}, {x, y, 591}, {lookX, lookY, 0}}; }

static void rating() {
    const CoverTuning tuning;
    const CoverLine wall = line({{0, 0, 0}, {2000, 0, 0}});
    const CoverSpot ahead = COVER_Rate(wall, from(1000, -300), -1, tuning);
    CHECK(ahead && ahead.segment == 0 && std::fabs(ahead.distance - 300) < 0.01f && std::fabs(ahead.score - 1) < 0.001f);
    CHECK(!COVER_Rate(wall, from(1000, -480), -1, tuning)); // out of reach
    CHECK(!COVER_Rate(wall, from(1000, 300, 0, -1), -1, tuning)); // from behind
    const CoverSpot aside = COVER_Rate(wall, from(1000, -300, 1, 0), -1, tuning);
    CHECK(aside && aside.score < ahead.score);
    CHECK(!COVER_Rate(wall, from(1000, -300, 0, -1), -1, tuning)); // looks away
    CHECK(COVER_Rate(wall, from(1000, -300, 1, 0), 0, tuning).score == 2); // found a moment ago
    auto raised = from(1000, -300);
    raised.feet.z = 100;
    CHECK(!COVER_Rate(wall, raised, -1, tuning));
    raised.feet.z = 90;
    CHECK(COVER_Rate(wall, raised, -1, tuning));
    raised.feet.z = -100;
    CHECK(COVER_Rate(wall, raised, -1, tuning));
    raised.feet.z = -110;
    CHECK(!COVER_Rate(wall, raised, -1, tuning));

    // A box stands on the line: what is behind its front cannot be seen
    const CoverLine box = line({{0, 0, 0}, {900, 0, 0}, {900, -200, 0}, {1100, -200, 0}, {1100, 0, 0}, {2000, 0, 0}});
    CHECK(COVER_Rate(box, from(1000, -400), -1, tuning).segment == 2);
    CHECK(COVER_Sees(box, 2, {1000, -400, 0}, {1000, -200, 0}, tuning));
    CHECK(!COVER_Sees(box, 0, {1000, -400, 0}, {800, 0, 0}, tuning));
    CHECK(COVER_Sees(box, 0, {500, -400, 0}, {500, 0, 0}, tuning));
    CHECK(!COVER_Sees(box, 5, {500, -400, 0}, {500, 0, 0}, tuning) && !COVER_Sees(box, -1, {500, -400, 0}, {500, 0, 0}, tuning));
    // Unless the box is on another floor
    CHECK(COVER_Sees(line({{0, 0, 0}, {900, 0, 0}, {900, -200, 400}, {1100, -200, 400}}), 0, {1000, -400, 0}, {800, 0, 0}, tuning));

    CHECK(!COVER_Rate({}, from(0, 0), -1, tuning) && !COVER_Rate(line({{0, 0, 0}}), from(0, 0), -1, tuning));
    CHECK(!COVER_Rate(line({{0, 0, 0}, {0, 0, 0}}), from(0, -10, 0, 0), -1, tuning));
}

static void choice() {
    const CoverTuning tuning;
    const std::vector<CoverLine> lines {line({{0, 0, 0}, {1000, 0, 0}}), {}, line({{1300, 0, 0}, {1300, -1000, 0}})}; // the last one faces -x
    CHECK(COVER_Find(lines, from(900, -300), {}, tuning).line == 0);
    const CoverSpot right = COVER_Find(lines, from(900, -300, 1, 0), {}, tuning);
    CHECK(right.line == 2 && right.segment == 0);
    CHECK(COVER_Find(lines, from(900, -300), right, tuning).line == 2); // stays with it
    CHECK(!COVER_Find(lines, from(5000, -300), {}, tuning) && !COVER_Find({}, from(0, 0), {}, tuning));
}

static void runs() {
    const CoverTuning tuning;
    auto run = [&](const std::vector<CoverLine>& lines, float x = 500, int32_t segment = 0) { return COVER_Run(lines, 0, segment, {x, -126, 0}, tuning); };
    const CoverLine wall = line({{0, 0, 0}, {1000, 0, 0}});
    CoverRun r = run({wall});
    CHECK(near(r.left, 0, 0, 0) && near(r.right, 1000, 0, 0) && near(r.normal, 0, -1, 0) && std::fabs(r.Width() - 1000) < 0.01f);
    // Goes on over the next segment and another line, in any order, and not round the corner
    r = run({line({{0, 0, 0}, {1000, 0, 0}, {1500, 0, 0}, {1500, 900, 0}}), line({{2000, 10, 0}, {2600, 10, 0}}), line({{1520, 10, 0}, {2000, 10, 0}})});
    CHECK(near(r.left, 0, 0, 0) && near(r.right, 2600, 0, 0));
    r = run({wall, line({{1040, 0, 0}, {2000, 0, 0}})}); // too far apart
    CHECK(near(r.right, 1000, 0, 0));
    r = run({wall, line({{1000, 0, 0}, {2000, 150, 0}})}); // too much of a turn
    CHECK(near(r.right, 1000, 0, 0));
    r = run({wall, line({{2000, 0, 0}, {1000, 0, 0}})}); // the other side of a wall
    CHECK(near(r.right, 1000, 0, 0));
    r = run({wall, line({{1000, 0, 400}, {2000, 0, 400}})}); // another floor
    CHECK(near(r.right, 1000, 0, 0));
    // What stands in the way ends it
    r = run({wall, line({{800, -50, 0}, {800, -500, 0}}), line({{100, -500, 0}, {100, -200, 0}})});
    CHECK(near(r.left, 100, 0, 0) && near(r.right, 800, 0, 0));
    r = run({wall, line({{800, -300, 0}, {800, -500, 0}})}); // not that far out
    CHECK(near(r.right, 1000, 0, 0));
    CHECK(run({wall, line({{400, -150, 0}, {600, -150, 0}})}).Width() < 0.01f);
    r = run({line({{0, 0, 0}, {1000, 0, 100}})}); // up a slope
    CHECK(near(r.right, 1000, 0, 100));
}

static void stays() {
    const CoverTuning tuning;
    std::vector<CoverLine> lines {line({{0, 0, 0}, {1000, 0, 0}, {2000, 0, 0}, {2000, 1000, 0}})};
    lines[0].id = 5;
    CoverStay stay;
    Vector place, feet {500, -400, 0};
    CHECK(!stay.Update(lines, feet, 0.1f, tuning, place) && !stay.Enter(lines, {}, feet, tuning));
    const CoverSpot spot {0, 0, 1, 400};
    CHECK(stay.Enter(lines, spot, feet, tuning) && stay.IsIn() && !stay.HasArrived());
    CHECK(stay.Update(lines, feet, 0.1f, tuning, place) && near(place, 500, -126.422f, 0) && !stay.HasArrived());
    feet = place;
    CHECK(stay.Update(lines, feet, 0.1f, tuning, place) && stay.HasArrived());
    CHECK(near(stay.Along({1, 1, 0}), 1, 0, 0) && near(stay.Along({0, 1, 0}), 0, 0, 0));
    // Along both segments to the end, where it stops before the corner
    for (int i = 0; i < 40; i++) {
        feet.x += 50;
        CHECK(stay.Update(lines, feet, 0.1f, tuning, place));
        feet = place;
    }
    CHECK(near(feet, 2000 - 126.422f, -126.422f, 0));
    lines.insert(lines.begin(), line({{0, 9000, 0}, {1000, 9000, 0}})); // another level was loaded
    CHECK(stay.Update(lines, feet, 0.1f, tuning, place) && near(place, feet.x, feet.y, 0));
    auto leaves = [&](Vector at) { CoverStay copy = stay; return !copy.Update(lines, at, 0.1f, tuning, place) && !copy.IsIn(); };
    CHECK(!leaves({feet.x, -150, 0}) && leaves({feet.x, -160, 0}) && leaves({feet.x, -90, 0}));
    CHECK(!leaves({feet.x, feet.y, 90}) && leaves({feet.x, feet.y, 100}) && !leaves({feet.x, feet.y, -100}) && leaves({feet.x, feet.y, -110}));
    lines.pop_back(); // its level is gone
    CHECK(leaves(feet));

    // Somebody who cannot get there gives up
    lines = {line({{0, 0, 0}, {1000, 0, 0}})};
    feet = {500, -400, 0};
    CHECK(stay.Enter(lines, spot, feet, tuning));
    int frames = 0;
    while (stay.Update(lines, feet, 0.1f, tuning, place)) frames++;
    CHECK(frames >= 13 && frames <= 15);
    CHECK(stay.Enter(lines, spot, feet, tuning));
    stay.Leave();
    CHECK(!stay.IsIn());
    CHECK(!stay.Enter({line({{0, 0, 0}, {240, 0, 0}})}, spot, feet, tuning) && stay.Enter({line({{0, 0, 0}, {255, 0, 0}})}, spot, feet, tuning)); // narrow
    CHECK(!stay.Enter({line({{0, 0, 0}})}, spot, feet, tuning) && !stay.Enter({}, spot, feet, tuning));
}

static void moves() {
    const CoverTuning tuning;
    std::vector<CoverLine> lines;
    CoverRun run;
    CoverView view;
    const CoverIsFree free = [](const Vector&, const Vector&) { return true; };
    // Somebody near the right end of the first segment, who looks to the right along it
    auto stand = [&](std::vector<CoverLine> all, float x = 1000 - 126) {
        lines = std::move(all);
        for (size_t i = 0; i < lines.size(); i++) lines[i].id = uint32_t(i + 10);
        view = {{x, -126.422f, 0}, {x, -126.422f, 591}, {1, 0.1f, 0}};
        run = COVER_Run(lines, 0, 0, view.feet, tuning);
    };
    auto corner = [&](bool right = true, const CoverIsFree& isFree = {}) { return COVER_Corner(lines, run, view, right, tuning, isFree); };
    auto swap = [&](bool right = true, const CoverIsFree& isFree = {}) { return COVER_Swap(lines, run, view, right, tuning, isFree); };
    const std::vector<Vector> wall {{0, 0, 0}, {1000, 0, 0}};

    // Round the outside of a box, over the place in front of its edge
    stand({line({{0, 0, 0}, {1000, 0, 0}, {1000, 1000, 0}})});
    CHECK(COVER_IsAtEnd(run, view.feet, true, tuning) && !COVER_IsAtEnd(run, view.feet, false, tuning));
    CoverMove to = corner(true, free);
    CHECK(to && to.line == 0 && to.segment == 1 && !to.gentle && to.numPlaces == 3);
    CHECK(near(to.places[0], 1126.422f, -126.422f, 0) && near(to.places[1], 1126.422f, -126.422f, 0) && near(to.places[2], 1126.422f, 126.422f, 0));
    CHECK(!corner(false) && !swap());
    CHECK(!corner(true, [](const Vector&, const Vector& b) { return b.y < 0; })); // something stands there
    view.look = {-1, -1, 0}; // looks away from it, by more than 120 degrees
    CHECK(!corner());
    // The same to the left
    stand({line({{0, 0, 0}, {1000, 0, 0}}), line({{0, 1000, 0}, {0, 0, 0}})}, 126);
    view.look = {-1, 0.1f, 0};
    to = corner(false);
    CHECK(to && to.line == 1 && near(to.places[to.numPlaces - 1], -126.422f, 126.422f, 0) && !corner(true));
    // Too far from the corner
    stand({line({{0, 0, 0}, {1000, 0, 0}, {1000, 1000, 0}})}, 400);
    CHECK(!corner());
    // Into an inner corner, straight there
    stand({line({{0, 0, 0}, {1000, 0, 0}}), line({{1000, 0, 0}, {1000, -1000, 0}})});
    to = corner();
    CHECK(to && to.line == 1 && to.numPlaces == 1 && near(to.places[0], 1000 - 126.422f, -126.422f, 0));
    // A narrow side: to its far end, which is its middle if there is no room for two
    stand({line({{0, 0, 0}, {1000, 0, 0}, {1000, 260, 0}})});
    to = corner();
    CHECK(to && near(to.places[to.numPlaces - 1], 1126.422f, 260 - 126.422f, 0));
    stand({line({{0, 0, 0}, {1000, 0, 0}, {1000, 200, 0}})}); // and nobody fits there
    CHECK(!corner());
    // Gentle ones
    stand({line({{0, 0, 0}, {1000, 0, 0}, {1900, 500, 0}})});
    CHECK(corner().gentle);
    stand({line({{0, 0, 0}, {1000, 0, 0}, {1600, 800, 0}})});
    CHECK(corner() && !corner().gentle);
    // The other side of a wall, and another floor
    stand({line(wall), line({{1000, 50, 0}, {0, 50, 0}}), line({{1000, 0, 400}, {1000, 1000, 400}})});
    CHECK(!corner());

    // Across a gap
    stand({line(wall), line({{2000, 0, 0}, {3000, 0, 0}})});
    to = swap(true, free);
    CHECK(to && to.line == 1 && to.numPlaces == 1 && near(to.places[0], 2126.422f, -126.422f, 0) && !corner());
    CHECK(!swap(true, [](const Vector&, const Vector&) { return false; }) && !swap(false));
    view.look = {1, -1, 0}; // 45 degrees further than along the cover
    CHECK(!swap());
    view.look = {-1, 0.5f, 0};
    CHECK(!swap());
    stand({line(wall), line({{2000, 0, 0}, {3000, 0, 0}})}, 500);
    CHECK(!swap()); // not at the end
    stand({line(wall), line({{2950, 0, 0}, {3950, 0, 0}})});
    CHECK(!swap());
    stand({line(wall), line({{2000, 500, 0}, {3000, 500, 0}})}); // too far aside
    CHECK(!swap());
    stand({line(wall), line({{2000, 0, 0}, {3000, 600, 0}})}); // turned too far
    CHECK(!swap());
    stand({line(wall), line({{3000, 0, 0}, {2000, 0, 0}})}); // its free side is the other one
    CHECK(!swap());
    stand({line(wall), line({{2000, 0, 0}, {2200, 0, 0}})}); // narrow
    CHECK(!swap());
    stand({line(wall), line({{2200, 0, 0}, {3000, 0, 0}}), line({{1700, 0, 0}, {2000, 0, 0}})}); // the nearer one
    CHECK(swap().line == 2);
    CHECK(swap(true, [](const Vector&, const Vector& b) { return b.x > 2000; }).line == 1); // or the next if it is blocked

    // The way there, as somebody walks it
    stand({line({{0, 0, 0}, {1000, 0, 0}, {1000, 1000, 0}})});
    CoverTravel travel;
    Vector feet = view.feet, place;
    CoverSpot at;
    CHECK(!travel.Update(lines, feet, 0.1f, place, at) && !travel.IsOn());
    travel.Begin(lines, {}, feet, 1000);
    CHECK(!travel.IsOn());
    travel.Begin(lines, corner(), feet, 1000);
    bool wasOut = false;
    for (int i = 0; i < 100 && travel.Update(lines, feet, 0.05f, place, at) && travel.IsOn(); i++) {
        const float x = place.x - feet.x, y = place.y - feet.y, part = std::min(1.f, 50 / std::hypot(x, y));
        feet.x += x * part, feet.y += y * part;
        wasOut |= feet.x > 1100 && feet.y < -100;
    }
    CHECK(wasOut && at.line == 0 && at.segment == 1 && near(feet, 1126.422f, 126.422f, 0));
    CoverStay stay;
    CHECK(stay.Enter(lines, at, feet, tuning) && stay.Update(lines, feet, 0.1f, tuning, place) && stay.HasArrived() && near(place, feet.x, feet.y, 0));
    // Gives up if it cannot get there, or if the line is gone
    travel.Begin(lines, corner(), view.feet, 1000);
    int frames = 0;
    for (at = {}; travel.Update(lines, view.feet, 0.1f, place, at); ) frames++;
    CHECK(frames > 5 && frames < 20 && !at && !travel.IsOn());
    travel.Begin(lines, corner(), view.feet, 1000);
    lines.clear();
    CHECK(!travel.Update(lines, view.feet, 0.1f, place, at) && !travel.IsOn());
}

static void aims() {
    const CoverTuning tuning;
    const std::vector<CoverLine> lines {line({{0, 0, 0}, {2000, 0, 0}})};
    auto at = [&](float x) { return COVER_Run(lines, 0, 0, {x, -126.422f, 0}, tuning); };
    auto find = [&](float x, Vector look, bool low, const CoverIsFree& isFree = {}) {
        CoverAim::Input input;
        input.feet = {x, -126.422f, 0}, input.look = look, input.low = low;
        return CoverAim::Find(at(x), input, tuning, isFree);
    };
    CHECK(find(1000, {0, 1, 0}, true) == CoverAim::Over && find(1000, {0, 1, 0}, false) == CoverAim::None);
    CHECK(find(1874, {0, 1, 0}, false) == CoverAim::Right && find(126, {0, 1, 0}, false) == CoverAim::Left);
    CHECK(find(1874, {0, -1, 0}, false) == CoverAim::None && find(1000, {0, -1, 0}, true) == CoverAim::None && find(1874, {}, false) == CoverAim::None);
    CHECK(find(1874, {0, 1, 0}, false, [](const Vector&, const Vector&) { return false; }) == CoverAim::None);

    CoverAim aim;
    CoverAim::Input input;
    input.feet = {1874, -126.422f, 30}, input.look = {0, 1, 0};
    aim.Update(at(1874), input, 0.1f, tuning, {});
    CHECK(aim.Out() == CoverAim::None && !aim.Fires());
    input.pressed = true;
    aim.Update(at(1874), input, 0.1f, tuning, {});
    CHECK(aim.Out() == CoverAim::Right && !aim.IsReady() && !aim.Fires() && near(aim.Place(), 2126.422f, -126.422f, 30));
    input.pressed = false; // the shot waits until one is out, and comes once
    input.feet = aim.Place();
    aim.Update(at(1874), input, 0.1f, tuning, {});
    CHECK(aim.IsReady() && aim.Fires());
    aim.Update(at(1874), input, 0.1f, tuning, {});
    CHECK(aim.Out() == CoverAim::Right && !aim.Fires());
    input.pressed = true; // at once while one is out
    aim.Update(at(1874), input, 0.1f, tuning, {});
    CHECK(aim.Fires());
    input.pressed = false, input.aims = true; // stays as long as the key is held
    for (int i = 0; i < 20; i++) aim.Update(at(1874), input, 0.1f, tuning, {});
    CHECK(aim.Out() == CoverAim::Right);
    input.aims = false;
    for (int i = 0; i < 6; i++) aim.Update(at(1874), input, 0.1f, tuning, {});
    CHECK(aim.Out() == CoverAim::None && !aim.IsReady());

    // Over something low, after standing up. Where that is impossible the shot comes anyway
    input.low = input.crouched = input.pressed = true;
    aim.Update(at(1000), input, 0.1f, tuning, {});
    CHECK(aim.Out() == CoverAim::Over && !aim.Fires());
    input.pressed = input.crouched = false;
    aim.Update(at(1000), input, 0.1f, tuning, {});
    CHECK(aim.Fires());
    aim.Stop();
    input.crouched = input.pressed = true;
    int shots = 0, frames = 0;
    for (; !shots && frames < 20; frames++, input.pressed = false) { aim.Update(at(1000), input, 0.1f, tuning, {}); shots += aim.Fires(); }
    CHECK(shots == 1 && frames > 4 && frames < 9);
}

// Round a crate, which may be turned, tipped over or upside down
static void around() {
    const CoverTuning tuning;
    for (int pose = 0; pose < 4; pose++) {
        const float s = std::sqrt(0.5f);
        cdc::CollideShape box {};
        box.center = {1000, 2000, 150, 0};
        box.axes[0] = {s, s, 0, 0}, box.axes[1] = {-s, s, 0, 0}, box.axes[2] = {0, 0, 1, 0};
        if (pose == 1) box.axes[1] = {s, -s, 0, 0}, box.axes[2] = {0, 0, -1, 0};
        if (pose == 2) std::swap(box.axes[0], box.axes[2]);
        if (pose == 3) box.axes[0] = {0, 0, -1, 0}, box.axes[1] = {s, s, 0, 0}, box.axes[2] = {-s, s, 0, 0};
        for (float& half : box.half) half = 150;
        CoverLine crate;
        CHECK(COVER_Around(box, crate) && crate.points.size() == 5);
        CHECK(near(crate.points[4], crate.points[0].x, crate.points[0].y, 0));
        for (uint32_t i = 0; i < 4; i++) {
            const Vector a = crate.points[i], b = crate.points[i + 1], n = crate.Normal(i);
            const Vector middle {(a.x + b.x) / 2, (a.y + b.y) / 2, 0, 0};
            CHECK(std::fabs(a.z) < 0.01f && near(middle, 1000 + n.x * 150, 2000 + n.y * 150, 0)); // the free side is outside
            const CoverRun run = COVER_Run({crate}, 0, int32_t(i), middle, tuning);
            CHECK(std::fabs(run.Width() - 300) < 0.1f);
            // Each side is found from its front, and both corners lead round it
            const Vector feet {middle.x + n.x * tuning.wall, middle.y + n.y * tuning.wall, 0, 0};
            const CoverView view {feet, {feet.x, feet.y, 591, 0}, {-n.x, -n.y, 0, 0}};
            const CoverSpot spot = COVER_Find({crate}, view, {}, tuning);
            CHECK(spot && spot.segment == int32_t(i));
            CHECK(COVER_Corner({crate}, run, view, true, tuning, {}).segment == int32_t((i + 1) % 4));
            CHECK(COVER_Corner({crate}, run, view, false, tuning, {}).segment == int32_t((i + 3) % 4));
        }
        box.center.y = std::numeric_limits<float>::quiet_NaN();
        CHECK(!COVER_Around(box, crate) && crate.points.empty());
    }
}

void coverChecks() {
    around();
    aims();
    moves();
    runs();
    stays();
    points();
    places();
    rating();
    choice();
}
