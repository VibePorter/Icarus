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

void coverChecks() {
    points();
    places();
    rating();
    choice();
}
