#include "render.h"
#include "cdc/dtp/lookat.h"
#include "cdcResource/CharacterData.h"
#include "cdcResource/GenericSection.h"
#include "game/AI/Awareness.h"
#include "game/AI/BurstFire.h"
#include "game/AI/CoverChoice.h"
#include "game/Weapon/WeaponKinds.h"
#include "game/dtp/weaponsettings.h"
#include <cmath>
#include <functional>

// What hostile people see, when they notice it, and their states. All numbers are made up.
using namespace cdc;

static unsigned malformed = 0;
static constexpr float metre = 316.05f;

static void sight() {
    const SightShape shape {100, 10, 5, 2, 50, 20, 40}; // range, then width, up and down at the eyes and at the end
    Matrix eye {};
    for (int i = 0; i < 4; ++i) eye.m[i][i] = 1;
    auto sees = [&](float x, float y, float z) { return shape.Contains(eye, Vector {x, y, z, 0}); };
    CHECK(sees(0, 0, 0) && sees(0, -50, 0) && sees(0, -100, 0) && !sees(0, 1, 0) && !sees(0, -101, 0)); // along -y
    CHECK(sees(4.9f, 0, 0) && !sees(5.1f, 0, 0) && sees(24.9f, -100, 0) && !sees(25.1f, -100, 0) && !sees(-25.1f, -100, 0));
    CHECK(sees(14.9f, -50, 0) && !sees(15.1f, -50, 0) && sees(-14.9f, -50, 0)); // straight sides
    CHECK(sees(0, -100, 19.9f) && !sees(0, -100, 20.1f) && sees(0, -100, -39.9f) && !sees(0, -100, -40.1f));
    CHECK(sees(0, -50, 12.4f) && !sees(0, -50, 12.6f) && sees(0, -50, -20.9f) && !sees(0, -50, -21.1f));
    // Turned by 90 degrees and somewhere else: looks along x now
    eye = {};
    eye.m[0][1] = 1, eye.m[1][0] = -1, eye.m[2][2] = 1, eye.m[3][0] = 1000, eye.m[3][1] = 500, eye.m[3][2] = 30;
    CHECK(sees(1050, 500, 30) && !sees(950, 500, 30) && sees(1100, 524, 30) && !sees(1100, 526, 30) && !sees(1000, 450, 30));
    CHECK(!SightShape {}.Contains(eye, Vector {1000, 500, 30, 0}));
}

static const dtp::ReactionCurve::Point look[] {{0, 0}, {10, 0}, {20, 2}}, attack[] {{0, .5f}, {10, .5f}, {10, 1}, {20, 1}};

static void curves() {
    const dtp::ReactionCurve curve {3, look}, step {4, attack};
    CHECK(curve.Seconds(0) == 0 && curve.Seconds(10 * metre) == 0 && curve.Seconds(20 * metre) == 2 && curve.Seconds(900 * metre) == 2);
    const float middle = curve.Seconds(std::sqrt(250.f) * metre); // halfway between the squares
    CHECK(std::fabs(middle - 1) < 1e-3f);
    CHECK(step.Seconds(9.9f * metre) == .5f && std::fabs(step.Seconds(10.1f * metre) - 1) < 1e-3f);
    CHECK((dtp::ReactionCurve {0, nullptr}).Seconds(5) == 0);
}

static void states() {
    dtp::NpcSettings settings {};
    settings.disturbancePartly = {3, look};
    settings.threatPartly = {4, attack};
    const Vector at {1, 2, 3, 0}, there {4, 5, 6, 0};
    SightData data;
    data.calm.range = 1, data.searching.range = 2, data.hostile.range = 3;
    auto pass = [&](Awareness& mind, bool sees, float metres, Vector where) {
        CHECK(mind.Wait(Awareness::interval));
        return mind.Look(sees, where, metres * metre, settings);
    };
    {
        Awareness mind; // near: suspicious at once, hostile after half a second
        CHECK(mind.state == AiState::Calm && &mind.Shape(data) == &data.calm);
        CHECK(pass(mind, true, 5, at) && mind.state == AiState::Suspicious && mind.knowsPlace && mind.lastSeen.y == 2);
        CHECK(&mind.Shape(data) == &data.calm);
        CHECK(pass(mind, true, 5, there) && mind.state == AiState::Hostile && &mind.Shape(data) == &data.hostile && mind.lastSeen.y == 5);
        unsigned looks = 1;
        while (!pass(mind, false, 5, at)) CHECK(++looks < 100);
        CHECK(mind.state == AiState::LostTarget && looks * Awareness::interval == Awareness::forgetTarget);
        CHECK(mind.lastSeen.y == 5 && mind.knowsPlace && &mind.Shape(data) == &data.searching);
        Awareness again = mind;
        for (looks = 1; !pass(mind, false, 5, at); ++looks) CHECK(looks < 100);
        CHECK(mind.state == AiState::CalmedDown && !mind.knowsPlace && &mind.Shape(data) == &data.calm);
        CHECK(!pass(again, true, 5, at) && pass(again, true, 5, at) && again.state == AiState::Hostile);
    }
    {
        Awareness mind; // far: two seconds until something is there, one more until it is a threat
        unsigned looks = 1;
        while (!pass(mind, true, 20, at)) CHECK(++looks < 100 && mind.state == AiState::Calm);
        CHECK(looks == 5 && mind.state == AiState::Suspicious);
        CHECK(!pass(mind, true, 20, at) && pass(mind, true, 20, at) && mind.state == AiState::Hostile);
    }
    {
        Awareness mind; // a short glance from afar is nothing, and time does not add up over breaks
        for (int i = 0; i < 20; ++i) CHECK(!pass(mind, i % 4 != 3, 20, at));
        CHECK(mind.state == AiState::Calm);
    }
    {
        Awareness mind; // suspicious, but then there is nothing
        CHECK(pass(mind, true, 5, at));
        unsigned looks = 1;
        while (!pass(mind, false, 5, at)) CHECK(++looks < 100);
        CHECK(mind.state == AiState::Calm && !mind.knowsPlace);
    }
    Awareness mind; // looks at once, then twice per second
    CHECK(mind.Wait(.01f) && !mind.Wait(.25f) && !mind.Wait(.2f) && mind.Wait(.1f) && !mind.Wait(0));
}

static void attacked() {
    Awareness mind;
    const Vector from {7, 8, 9, 0};
    CHECK(mind.Attacked(from) && mind.state == AiState::Hostile && mind.knowsPlace && mind.lastSeen.z == 9 && !mind.Attacked(from));
    dtp::NpcSettings settings {};
    CHECK(mind.Wait(Awareness::interval) && !mind.Look(false, from, 1, settings) && mind.state == AiState::Hostile); // looks around first
}

static void hearing() {
    StepNoise steps;
    CHECK(steps.Radius(100) == 0); // no data
    steps.speed = 310, steps.radius = 1000;
    for (uint32_t i = 0; i < 32; ++i) steps.curve[i] = i < 12 ? 0 : uint8_t((i - 11) * 12 + 15);
    steps.curve[31] = 255;
    CHECK(steps.Radius(0) == 0 && steps.Radius(-5) == 0 && steps.Radius(NAN) == 0 && steps.Radius(100) == 0);
    CHECK(std::fabs(steps.Radius(120) - 27 / 255.f * 1000) < .01f && std::fabs(steps.Radius(125) - 33 / 255.f * 1000) < .01f);
    CHECK(steps.Radius(310) == 1000 && steps.Radius(1e9f) == 1000);

    const Vector there {1, 2, 3, 0}, other {4, 5, 6, 0};
    const dtp::NpcSettings settings {};
    Awareness mind;
    CHECK(mind.Heard(there) && mind.state == AiState::Suspicious && mind.knowsPlace && mind.lastSeen.x == 1);
    CHECK(!mind.Heard(other) && mind.state == AiState::Suspicious && mind.lastSeen.x == 4);
    for (float t = 0; t < Awareness::forgetTarget + 1; t += Awareness::interval) { CHECK(mind.Wait(Awareness::interval)); mind.Look(false, there, 1, settings); }
    CHECK(mind.state == AiState::Calm && !mind.knowsPlace && mind.Heard(there)); // forgotten, and heard again
    CHECK(mind.Attacked(other) && !mind.Heard(there) && mind.state == AiState::Hostile && mind.lastSeen.x == 4);
}

static dtp::WeaponSettings rifle() {
    dtp::WeaponSettings s {};
    s.interval = .1f, s.magazine = 10, s.numBursts = 2;
    s.bursts[0] = {1, 1, 2, 4, 1, 3, 0, 0};
    s.bursts[1] = {1, 1, 20, 20, 1, 1, 0, 0};
    for (float& ring : s.spreadRings) ring = 1;
    return s;
}

static void bursts() {
    const auto s = rifle();
    float value = 0;
    auto random = [&] { return value; };
    auto count = [&](BurstFire& fire, uint32_t row, float seconds, bool may = true) { // in steps of 1/100 s
        uint32_t shots = 0;
        for (int i = 0; i < int(seconds * 100 + .5f); ++i) shots += fire.Update(s, row, may, 2, .01f, random);
        return shots;
    };
    {
        BurstFire fire; // the first shot at once, two per burst, one second between them
        CHECK(!fire.IsFiring() && fire.Update(s, 0, true, 2, .01f, random) == 1 && fire.IsFiring() && fire.Loaded() == 9);
        CHECK(count(fire, 0, .05f) == 0 && count(fire, 0, .1f) == 1 && !fire.IsFiring());
        CHECK(count(fire, 0, .9f) == 0 && count(fire, 0, .2f) == 1);
    }
    {
        BurstFire fire;
        value = 1; // the most shots and the longest pause
        CHECK(count(fire, 0, 1) == 4 && count(fire, 0, 2) == 0 && count(fire, 0, 1) == 4);
        value = 0;
    }
    {
        BurstFire fire; // empty after ten, then two seconds to reload
        CHECK(count(fire, 1, 1.5f) == 10 && !fire.IsFiring() && count(fire, 1, 1.2f) == 0 && count(fire, 1, .8f) > 0);
    }
    {
        BurstFire fire; // the target is gone within a burst: a pause comes first
        CHECK(count(fire, 1, .25f) == 3 && fire.IsFiring() && count(fire, 1, .01f, false) == 0 && !fire.IsFiring());
        CHECK(count(fire, 1, .9f) == 0 && count(fire, 1, .5f) > 0);
        BurstFire waits;
        CHECK(count(waits, 1, 5, false) == 0 && waits.Update(s, 1, true, 2, .01f, random) == 1); // no shots are saved up
    }
    {
        BurstFire fire; // a long frame
        CHECK(fire.Update(s, 1, true, 0, 100, random) == BurstFire::mostShots && fire.Update(s, 1, true, 0, .01f, random) <= 1);
    }
    BurstFire none;
    auto broken = s;
    CHECK(!none.Update(s, 2, true, 2, 1, random) && !none.Update(s, 99, true, 2, 1, random));
    broken.numBursts = 99;
    CHECK(!none.Update(broken, 5, true, 2, 1, random) && !none.Update(broken, 3, true, 2, 1, random)); // without shots
    broken.interval = 0;
    CHECK(!none.Update(broken, 0, true, 2, 1, random));
    broken = s, broken.magazine = 0;
    CHECK(!none.Update(broken, 0, true, 2, 1, random) && !none.IsFiring());
}

static void directions() {
    auto s = rifle();
    s.spreadMin = 10;
    CHECK(std::fabs(PersonSpread(s, 90, 1) - .1f) < 1e-6f && std::fabs(PersonSpread(s, 90, 2) - .05f) < 1e-6f); // to the side of a picture of 90 degrees
    CHECK(PersonSpread(s, 90, 0) == PersonSpread(s, 90, 1) && PersonSpread(s, 0, 1) == 0 && PersonSpread(s, NAN, 1) == 0 && PersonSpread(s, 180, 1) == 0);
    const Vector from {0, 0, 10, 0}, to {0, -50, 10, 0};
    Vector d = ShotDirection(s, from, to, .1f, 0, 0, 0);
    CHECK(d.x == 0 && d.y == -1 && d.z == 0);
    for (int i = 0; i < 64; ++i) { // all within the cone, and the edge is reached in every direction
        d = ShotDirection(s, from, to, .1f, 1, 1, i / 64.f);
        CHECK(std::fabs(std::sqrt(d.x * d.x + d.z * d.z) / -d.y - .1f) < 1e-4f && std::fabs(d.x * d.x + d.y * d.y + d.z * d.z - 1) < 1e-5f);
    }
    d = ShotDirection(s, from, Vector {0, 0, 99, 0}, .1f, 1, 1, .3f); // straight up
    CHECK(std::isfinite(d.x) && d.z > .99f);
    d = ShotDirection(s, from, from, .1f, 1, 1, .3f);
    CHECK(std::isfinite(d.x) && std::isfinite(d.y) && std::isfinite(d.z));
}

static void hits() {
    const Vector feet {0, -50, 0, 0};
    float at = -1;
    auto shot = [&](Vector from, Vector to) { at = -1; return ShotHitsBody(from, to, feet, 20, 5, at); };
    CHECK(shot({0, 0, 10, 0}, {0, -100, 10, 0}) && std::fabs(at - .45f) < 1e-5f);
    CHECK(shot({4.9f, 0, 10, 0}, {4.9f, -100, 10, 0}) && !shot({5.1f, 0, 10, 0}, {5.1f, -100, 10, 0}) && at == -1);
    CHECK(!shot({0, 0, 21, 0}, {0, -100, 21, 0}) && !shot({0, 0, -1, 0}, {0, -100, -1, 0}));
    CHECK(shot({0, 0, 30, 0}, {0, -100, -10, 0})); // from above
    CHECK(!shot({0, 0, 10, 0}, {0, -40, 10, 0}) && !shot({0, 0, 10, 0}, {0, 100, 10, 0}) && !shot({0, -60, 10, 0}, {0, -100, 10, 0})); // too short, away, behind
    CHECK(shot({0, -50, 10, 0}, {0, -100, 10, 0}) && at == 0); // from within
    CHECK(!shot({0, -50, 10, 0}, {0, -50, 99, 0}) && !shot({0, 0, 10, 0}, {0, 0, 10, 0}));
}

static void weapons() {
    CHECK(WEAPON_FindNpcWeapon(1531) && WEAPON_FindNpcWeapon(10570) && !WEAPON_FindNpcWeapon(0) && !WEAPON_FindNpcWeapon(8562));
    for (auto& weapon : npcWeapons) CHECK(weapon.reloadSeconds > 0);
}

static void reader() {
    constexpr uint32_t SENSES = 0x6F0, SIZE = 0x760;
    auto read = [](bool valid, int32_t bone, const std::function<void(Part&)>& change) {
        Part p{0, 1, std::vector<char>(SIZE)};
        p.put(0, 0x53 << 16), p.put(4, 0xB00B), p.put(SENSES + 4, 0xABCD005F);
        for (uint32_t i = 0; i < 21; ++i) {
            const float v = i + 1.f;
            std::memcpy(&p.bytes[SENSES + 0x1C + i * 4], &v, 4);
        }
        change(p);
        GenericSection generic;
        ResolveSection* handlers[16] = {&generic};
        auto file = build({p});
        drm::Plan plan;
        CHECK(drm::decode(file.data(), file.size(), plan));
        SectionRecord record;
        CHECK(record.load<storage>(plan, file.data(), handlers, 1, [](uint32_t, ResolveSection&, uint32_t) {}));
        SightData data;
        data.eyeBone = 3;
        CHECK(readSight(record, reinterpret_cast<uintptr_t>(record.get(0)->base()), data) == valid && data.eyeBone == bone);
        malformed += !valid;
        if (bone >= 0) CHECK(data.calm.range == 1 && data.calm.farDown == 7 && data.searching.range == 8 && data.hostile.range == 15 && data.hostile.farDown == 21);
    };
    read(true, 0x5F, [](Part&) {});
    read(true, -1, [](Part& p) { p.put(0, 3 << 16); }); // the player
    read(true, -1, [](Part& p) { p.put(4, 0); });
    read(true, -1, [](Part& p) { p.put(SENSES + 4, 0xFFFF); });
    read(false, -1, [](Part& p) { p.put(SENSES + 0x30, 0x7FC00000); });
    read(false, -1, [](Part& p) { p.bytes.resize(SIZE - 0x20); });
}

static void stepReader() {
    constexpr uint32_t SIZE = 0x22C;
    auto read = [](bool valid, float radius, const std::function<void(Part&)>& change) {
        Part p{0, 1, std::vector<char>(SIZE)};
        p.put(0, 3 << 16), p.put(4, 0xB00B), p.put(0x78, 0x42C80000), p.put(0x228, 0x41200000); // 100, 10
        for (uint32_t i = 0; i < 32; ++i) p.bytes[0x208 + i] = char(i * 8);
        change(p);
        GenericSection generic;
        ResolveSection* handlers[16] = {&generic};
        auto file = build({p});
        drm::Plan plan;
        CHECK(drm::decode(file.data(), file.size(), plan));
        SectionRecord record;
        CHECK(record.load<storage>(plan, file.data(), handlers, 1, [](uint32_t, ResolveSection&, uint32_t) {}));
        StepNoise data;
        data.radius = 3;
        CHECK(readSteps(record, reinterpret_cast<uintptr_t>(record.get(0)->base()), data) == valid && data.radius == radius);
        malformed += !valid;
        if (radius > 0) CHECK(data.speed == 100 && data.curve[0] == 0 && data.curve[31] == 248);
    };
    read(true, 10, [](Part&) {});
    read(true, 0, [](Part& p) { p.put(0, 0x53 << 16); }); // somebody else
    read(true, 0, [](Part& p) { p.put(4, 0); });
    read(false, 0, [](Part& p) { p.put(0x228, 0x7FC00000); });
    read(false, 0, [](Part& p) { p.put(0x228, 0xC1200000); });
    read(false, 0, [](Part& p) { p.put(0x78, 0x7F800000); });
    read(false, 0, [](Part& p) { p.bytes.resize(SIZE - 4); });
}

using Point = dtp::CoverPoint;
// At a place, facing -y as the threat is there. Right is -x then
static Point coverAt(float x, float y, uint32_t flags) {
    Point p {};
    p.right[0] = -1, p.facing[1] = -1, p.up[2] = 1, p.position[0] = x, p.position[1] = y, p.flags = flags | Point::Usable;
    return p;
}
static bool isNear(const Vector& a, float x, float y, float z) { return std::fabs(a.x - x) < .01f && std::fabs(a.y - y) < .01f && std::fabs(a.z - z) < .01f; }

static void coverGeometry() {
    const Point over = coverAt(0, 0, Point::Over), leftOnly = coverAt(0, 0, Point::Left), low = coverAt(0, 0, Point::LowRight);
    CHECK(COVERPOINT_Faces(over, {0, -1000, 0, 0}) && COVERPOINT_Faces(over, {999, -1000, 0, 0}) && !COVERPOINT_Faces(over, {1002, -1000, 0, 0}));
    CHECK(!COVERPOINT_Faces(over, {0, 1000, 0, 0}) && COVERPOINT_Faces(over, {0, 0, 0, 0}) && !COVERPOINT_Faces(over, {0, -1000, 1002, 0})); // high up
    // +x is at the left
    CHECK(COVERPOINT_CanShoot(leftOnly, {10, -1000, 0, 0}) && !COVERPOINT_CanShoot(leftOnly, {-10, -1000, 0, 0}) && !COVERPOINT_CanShoot(leftOnly, {10, 1000, 0, 0}));
    CHECK(COVERPOINT_CanShoot(low, {-10, -1000, 0, 0}) && !COVERPOINT_CanShoot(low, {10, -1000, 0, 0}));
    CHECK(COVERPOINT_CanShoot(over, {10, -1000, 0, 0}) && COVERPOINT_CanShoot(coverAt(0, 0, Point::Left | Point::LowRight), {-10, -1000, 0, 0}));
    CHECK(!COVERPOINT_CanShoot(coverAt(0, 0, 0), {0, -1000, 0, 0}));
    CHECK(COVERPOINT_IsLow(over) && COVERPOINT_IsLow(low) && !COVERPOINT_IsLow(leftOnly) && COVERPOINT_IsLow(coverAt(0, 0, Point::Left | Point::Over)));
    Vector at;
    CHECK(COVERPOINT_ShootFrom(over, {300, -1000, 0, 0}, at) && isNear(at, 0, 0, 410.865f));
    CHECK(COVERPOINT_ShootFrom(leftOnly, {1000, -1896.3f, 0, 0}, at) && isNear(at, 308.593f, -189.63f, 410.865f));
    CHECK(COVERPOINT_ShootFrom(low, {-1000, -1896.3f, 100, 0}, at) && isNear(at, -308.593f, -189.63f, 294.445f));
    CHECK(!COVERPOINT_ShootFrom(leftOnly, {-1000, -1000, 0, 0}, at) && !COVERPOINT_ShootFrom(leftOnly, {1000, 0, 0, 0}, at));
    // Where they stand
    const Vector threat {1000, -1000, 0, 0}, behind {0, 1000, 0, 0};
    CHECK(isNear(COVERPOINT_StandAt(leftOnly, behind, threat), 158.025f, 0, 0) && isNear(COVERPOINT_StandAt(low, behind, threat), -158.025f, 0, 0));
    CHECK(isNear(COVERPOINT_StandAt(over, behind, threat), 0, 0, 0));
    const Point both = coverAt(0, 0, Point::Left | Point::Right);
    CHECK(isNear(COVERPOINT_StandAt(both, {0, -1000, 0, 0}, {-1500, -1000, 0, 0}), -158.025f, 0, 0)); // comes from the front, the threat is right
    CHECK(isNear(COVERPOINT_StandAt(both, {0, -1000, 0, 0}, {1500, -1000, 0, 0}), 158.025f, 0, 0));
    CHECK(isNear(COVERPOINT_StandAt(coverAt(0, 0, Point::Left | Point::Over), behind, threat), 0, 0, 0));
}

static void coverFriends() {
    const Vector threat {0, -20 * metre, metre, 0};
    auto between = [&](Vector one) { return COVER_IsFriendBetween({0, 0, 0, 0}, threat, {one}, .05f); };
    CHECK(between({0, -10 * metre, 0, 0}) && !between({metre, -10 * metre, 0, 0}) && between({.4f * metre, -10 * metre, 0, 0}));
    CHECK(!between({0, -21 * metre, 0, 0}) && !between({0, 5 * metre, 0, 0}) && !COVER_IsFriendBetween({0, 0, 0, 0}, threat, {}, .05f));
    CHECK(between({.4f * metre, -.6f * metre, 0, 0}) && !between({.6f * metre, -.3f * metre, 0, 0})); // right in front
}

static void coverChoice() {
    const Vector self {0, 0, 0, 0}, threat {0, -20 * metre, 0, 0};
    std::vector<Point> all;
    CoverSearch search;
    auto reset = [&] {
        all.clear();
        search = {};
        search.self = self, search.threat = threat;
        search.nearest = 3 * metre, search.farthest = 60 * metre, search.bandNear = 3 * metre, search.bandFar = 30 * metre;
        search.way = 60 * metre, search.keepAway = 5 * metre, search.spacing = 1.5f * metre;
        search.findWay = [](VectorArg from, VectorArg to, std::vector<Vector>& path) { path = {from, to}; return true; };
        search.isFriendBetween = [](VectorArg) { return false; };
        search.isClear = [](VectorArg, Vector&) { return true; };
    };
    auto add = [&](float x, float y, uint32_t flags = Point::Over) { all.push_back(coverAt(x * metre, y * metre, flags)); };
    auto choose = [&] { // the index, -1 without one
        std::vector<const Point*> points {nullptr};
        for (const Point& p : all) points.push_back(&p);
        const Point* best = COVER_Choose(search, points);
        return best ? int(best - all.data()) : -1;
    };
    reset();
    CHECK(choose() == -1);
    add(5, -1), add(2, -1), add(3, 0);
    CHECK(choose() == 1); // the nearest
    search.taken = {&all[1]};
    CHECK(choose() == 0); // the one at 3 m is too close to the taken one
    search.taken.clear(), search.failed = {&all[1]};
    CHECK(choose() == 2);
    search.failed.clear(), all[1].state = 1;
    CHECK(choose() == 2);
    all[1].state = 0, all[1].flags &= ~Point::Usable;
    CHECK(choose() == 2);
    all[1].flags = Point::Usable;
    CHECK(choose() == 2);
    // The wrong side or direction
    reset(), add(1, 0, Point::Left), add(4, 0, Point::Right), add(6, 0);
    CHECK(choose() == 1); // the threat is at the right of both
    all[1].facing[1] = 1;
    CHECK(choose() == 2);
    // Distances to the threat
    reset(), add(0, -18), add(0, -2);
    CHECK(choose() == 1);
    reset(), add(0, 41);
    CHECK(choose() == -1);
    reset(), add(0, -1), search.way = .5f * metre;
    CHECK(choose() == -1);
    // A friend in the way, and nothing to walk on
    reset(), add(1, 0), add(3, 0);
    search.isFriendBetween = [](VectorArg place) { return place.x < 2 * metre; };
    CHECK(choose() == 1);
    search.findWay = [](VectorArg, VectorArg, std::vector<Vector>&) { return false; };
    CHECK(choose() == -1);
    // Something in the way of the shot. Close to the threat it does not count
    reset(), add(1, 0), add(3, 0);
    search.isClear = [&](VectorArg from, Vector& hit) { hit = {from.x, -metre, 0, 0}; return from.x > 2 * metre; };
    CHECK(choose() == 1);
    search.isClear = [&](VectorArg, Vector& hit) { hit = {metre, -19 * metre, 0, 0}; return false; };
    CHECK(choose() == 0);
    // Not past the threat: after the first bad way only what lies away from it is left
    reset(), add(4, -14), add(6, -2), add(0, 20);
    search.findWay = [&](VectorArg from, VectorArg to, std::vector<Vector>& path) { path = {from, to}; if (to.y < -metre) path.insert(path.begin() + 1, threat); return true; };
    CHECK(choose() == 2);
    all.erase(all.begin() + 2), add(0, 20), search.findWay = [&](VectorArg from, VectorArg to, std::vector<Vector>& path) { path = {from, threat, to}; return true; };
    CHECK(choose() == -1);
    // Who has one only takes another that is not further from the best distance, here 16.5 m
    reset(), add(0, -3), add(1, 0), add(1, -3.5f);
    search.current = &all[0];
    CHECK(choose() == 2 && COVER_IsStillGood(search));
    all.pop_back();
    CHECK(choose() == 0); // stays
    search.threat = {0, 20 * metre, 0, 0}; // flanked
    CHECK(choose() == -1 && !COVER_IsStillGood(search));
    search.threat = {0, -34 * metre, 0, 0}; // too far away
    CHECK(!COVER_IsStillGood(search));
    // Only the 50 nearest are tried
    reset();
    for (int i = 0; i < 50; ++i) add(2 + i * .01f, 0, Point::Left); // +x: the threat is at their right
    add(5, 0);
    CHECK(choose() == -1);
    all.erase(all.begin());
    CHECK(choose() == 49);
}

static void coverFight() {
    using Step = CoverFight::Step;
    using Order = CoverFight::Order;
    CoverFight f;
    CHECK(f.Update(false, true, false, 1) == Order::Nothing && f.Now() == Step::None);
    f.Take();
    CHECK(f.Update(true, false, false, 9) == Order::Nothing && f.Now() == Step::Going);
    CHECK(f.Update(false, true, false, .1f) == Order::Nothing && f.Now() == Step::Hidden);
    CHECK(f.Update(false, true, false, 1) == Order::Nothing && f.Update(false, true, false, .6f) == Order::GoOut);
    CHECK(f.Update(true, false, false, 1) == Order::Nothing && f.Update(false, true, false, .1f) == Order::Nothing && f.Now() == Step::Out);
    CHECK(f.Update(false, true, true, 9) == Order::Nothing && f.Update(false, true, false, .4f) == Order::Nothing && f.Update(false, true, false, .2f) == Order::GoBack);
    CHECK(f.Now() == Step::Going);
    for (int i = 0; i < CoverFight::mostMisses; ++i) { // no shot
        CHECK(f.Update(false, true, false, .1f) == Order::Nothing && f.Update(false, true, false, 2) == Order::GoOut && f.Update(false, true, false, .1f) == Order::Nothing);
        CHECK(f.Update(false, true, false, 2.9f) == Order::Nothing);
        CHECK(f.Update(false, true, false, .2f) == (i + 1 < CoverFight::mostMisses ? Order::GoBack : Order::GiveUp));
    }
    CHECK(f.Now() == Step::None);
    f.Take();
    CHECK(f.Update(false, false, false, .1f) == Order::GiveUp && f.Now() == Step::None); // did not get there
    f.Take(CoverFight::hideLow); // crouched, each time
    for (int i = 0; i < 2; ++i) {
        CHECK(f.Update(false, true, false, .1f) == Order::Nothing && f.Update(false, true, false, 2.4f) == Order::Nothing && f.Now() == Step::Hidden);
        CHECK(f.Update(false, true, false, .2f) == Order::GoOut && f.Update(true, true, false, .5f) == Order::Nothing && f.Now() == Step::GoingOut); // stands up
        CHECK(f.Update(false, true, false, .1f) == Order::Nothing && f.Now() == Step::Out);
        CHECK(f.Update(false, true, true, 1) == Order::Nothing && f.Update(false, true, false, .6f) == Order::GoBack);
    }
    f.Take();
    CHECK(f.Update(false, true, false, .1f) == Order::Nothing && f.Update(false, true, false, 1.6f) == Order::GoOut); // standing again
}

int main() {
    coverGeometry();
    coverFriends();
    coverChoice();
    coverFight();
    sight();
    curves();
    states();
    attacked();
    hearing();
    bursts();
    directions();
    hits();
    weapons();
    reader();
    stepReader();
    std::printf("%zu-bit enemies passed, %u malformed objects\n", sizeof(void*) * 8, malformed);
}
