#include "game/Actor/Cover.h"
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

void coverChecks() {
    runs();
    stays();
    points();
    places();
    rating();
    choice();
}
