#include "render.h"
#include "cdcResource/CharacterData.h"
#include "cdcResource/GenericSection.h"
#include "cdcWorld/cdcWorldTypes.h"
#include "cdcAnim/AnimFragment.h"
#include "cdcAnim/PoseMatrices.h"
#include "cdcCollide/Walk.h"
#include "game/LightList.h"
#include "game/Weapon/ArmsMovement.h"
#include "game/Weapon/BulletMarks.h"
#include "game/Weapon/CameraShakes.h"
#include "game/Weapon/EyeMovement.h"
#include "game/Weapon/HitParticles.h"
#include "game/Weapon/Weapon.h"
#include "game/Weapon/WeaponKinds.h"
#include "game/Weapon/WeaponMotion.h"
#include "game/dtp/camerashake.h"
#include "game/dtp/hiteffect.h"
#include "game/StartupEffects.h"
#include "game/dtp/objecttypes/globaldatabase.h"
#include "game/dtp/weaponsettings.h"
#include <cmath>
#include <functional>

static bool near(float a, float b) { return std::fabs(a - b) < 1e-4f; }

static dtp::WeaponSettings example() {
    dtp::WeaponSettings s{};
    s.magazine = 3, s.bullets = 1, s.interval = .5f;
    s.spreadMin = 2, s.spreadMax = 10, s.spreadShot = 4, s.spreadRecovery = 8;
    s.spreadRings[0] = 3, s.spreadRings[6] = 1;
    return s;
}

static void rounds() {
    const auto s = example();
    Weapon w;
    CHECK(!w.IsLoaded() && w.Trigger(s) == Weapon::Nothing); // not in the hands
    w.Load(3), w.drawn = true;
    CHECK(w.IsLoaded() && !w.Reload(s, 9, 1)); // full
    CHECK(w.Trigger(s) == Weapon::Fired && w.Loaded() == 2 && !w.CanShoot());
    CHECK(w.Trigger(s) == Weapon::Nothing && !w.Reload(s, 9, 1) && w.Loaded() == 2); // too early
    CHECK(!w.Update(s, 9, .4f) && w.Trigger(s) == Weapon::Nothing);
    w.Update(s, 9, .2f);
    CHECK(w.Trigger(s) == Weapon::Fired);
    w.Update(s, 9, 1);
    CHECK(w.Trigger(s) == Weapon::Fired && !w.Loaded());
    w.Update(s, 9, 1);
    CHECK(w.Trigger(s) == Weapon::Empty && w.Trigger(s) == Weapon::Empty && !w.Loaded());

    CHECK(!w.Reload(s, 0, 1) && !w.Reload(s, 9, 0) && !w.Reload(s, 9, NAN) && w.Reload(s, 9, 1) && w.IsReloading() && !w.Reload(s, 9, 1));
    CHECK(w.Trigger(s) == Weapon::Nothing && !w.Update(s, 9, .5f) && w.Update(s, 9, .6f) == 3 && w.Loaded() == 3 && !w.IsReloading());
    CHECK(!w.Update(s, 9, 5) && w.Loaded() == 3); // only once

    w.Load(1);
    CHECK(w.Reload(s, 1, 1) && w.Update(s, 1, 2) == 1 && w.Loaded() == 2); // not enough for all
    CHECK(w.Reload(s, 5, 1) && w.Update(s, 5, 2) == 1 && w.Loaded() == 3); // only what is missing
    w.Load(0);
    CHECK(w.Reload(s, 5, 1));
    w.Holster();
    CHECK(!w.IsReloading() && !w.Update(s, 5, 2) && !w.Loaded() && w.Trigger(s) == Weapon::Nothing);
}

static void automatic() {
    dtp::WeaponSettings s = example();
    s.magazine = 20, s.interval = .12f;
    for (float frame : {1 / 30.f, 1 / 60.f, 1 / 144.f}) { // the rate does not depend on the frames
        Weapon w;
        w.Load(1000), w.drawn = true;
        for (int i = 0; i < int(6 / frame + .5f); i++)
            w.Update(s, 0, frame), w.Trigger(s);
        CHECK(std::abs(int(1000 - w.Loaded()) - 50) <= 1);
    }
    Weapon w;
    w.Load(9), w.drawn = true;
    CHECK(w.Trigger(s) == Weapon::Fired);
    w.Update(s, 0, 5);
    CHECK(w.Trigger(s) == Weapon::Fired && !w.CanShoot() && w.Trigger(s) == Weapon::Nothing); // a long frame gives one shot

    CHECK(WEAPON_FindKind(1531) && !WEAPON_FindKind(1531)->isAutomatic && !WEAPON_FindKind(0) && !WEAPON_FindKind(8562));
    CHECK(WEAPON_FindKind(10569)->isAutomatic && WEAPON_FindKind(10569)->fireSound);
    for (const WeaponKind& kind : weaponKinds)
        for (const WeaponCue& cue : kind.reloadCues)
            CHECK(cue.sound && cue.at >= 0 && cue.at < kind.reloadSeconds);
}

static void motion() {
    using M = WeaponMotion;
    const M::Lengths lengths{1, .4f, .5f};
    M m;
    auto step = [&](bool drawn, bool fired, bool reloading, float seconds) { return m.Update(lengths, drawn, fired, reloading, seconds); };
    CHECK(!step(false, false, false, 1) && m.Now() == M::Hidden);
    CHECK(step(true, false, false, .1f) && m.Now() == M::Draw && m.Seconds() == 0);
    CHECK(!step(true, false, false, .6f) && m.Now() == M::Draw && near(m.Seconds(), .6f));
    CHECK(!step(true, false, false, .5f) && m.Now() == M::Idle);
    step(true, true, false, .1f);
    CHECK(m.Now() == M::Fire && m.Seconds() == 0);
    step(true, false, false, .3f), step(true, true, false, .01f);
    CHECK(m.Now() == M::Fire && m.Seconds() == 0); // the next shot begins again
    step(true, false, false, .5f);
    CHECK(m.Now() == M::Idle);
    step(true, true, true, .1f); // the last round, and it reloads by itself
    CHECK(m.Now() == M::Fire);
    step(true, false, true, .1f), step(true, false, true, 5);
    CHECK(m.Now() == M::Reload && near(m.Seconds(), 5)); // as long as the weapon says
    step(true, false, false, .1f);
    CHECK(m.Now() == M::Idle);
    step(false, false, false, .1f), step(false, false, false, .3f);
    CHECK(m.Now() == M::Holster && near(m.Seconds(), .3f));
    CHECK(step(true, false, false, .1f) && m.Now() == M::Draw); // changed its mind
    step(false, false, false, .1f), step(false, false, false, .6f);
    CHECK(m.Now() == M::Hidden && !step(false, false, false, .1f) && m.Now() == M::Hidden);
    step(true, false, false, .1f), m.Hide();
    CHECK(m.Now() == M::Hidden);

    const auto s = example();
    Weapon w;
    w.Load(3), w.drawn = true, w.Wait(1);
    CHECK(w.Trigger(s) == Weapon::Nothing && !w.Reload(s, 9, 1));
    w.Wait(.1f), w.Update(s, 0, .9f); // the longer one counts
    CHECK(!w.CanShoot());
    w.Update(s, 0, .2f);
    CHECK(w.Trigger(s) == Weapon::Fired);
}

static void movement() {
    using A = ArmsMovement;
    const A::Lengths lengths{1.2f, .6f, .5f, .4f};
    A arms;
    auto sum = [&] { float all = 0; for (int i = 0; i < A::numPoses; i++) { CHECK(arms.Weight(A::Pose(i)) >= 0); all += arms.Weight(A::Pose(i)); } return all; };
    auto go = [&](A::Player player, bool busy, int frames) { while (frames--) { arms.Update(lengths, player, busy, .02f); CHECK(near(sum(), 1) && arms.Step() >= 0 && arms.Step() < 1); } };
    CHECK(arms.Weight(A::Stand) == 1);
    go({}, false, 10);
    CHECK(near(arms.Weight(A::Stand), 1) && arms.Step() == 0);
    go({cdc::walkSpeedCrouched}, false, 100);
    CHECK(near(arms.Weight(A::Walk), 1));
    float before = arms.Step();
    go({cdc::walkSpeedCrouched}, false, 1);
    CHECK(near(std::fmod(arms.Step() - before + 1, 1.f), .02f / 1.2f)); // one step takes as long as its animation
    go({(cdc::walkSpeedCrouched + cdc::walkSpeed) / 2}, false, 100);
    CHECK(near(arms.Weight(A::Walk), .5f) && near(arms.Weight(A::Run), .5f));
    go({cdc::walkSpeedSprint, true}, false, 100);
    CHECK(near(arms.Weight(A::Sprint), 1));
    go({cdc::walkSpeedSprint, true}, true, 100); // the hands have to shoot
    CHECK(near(arms.Weight(A::Run), 1));
    go({cdc::walkSpeed, false, false}, false, 5), go({cdc::walkSpeed}, false, 5); // a step down
    CHECK(near(arms.Weight(A::Run), 1) && arms.Weight(A::Air) == 0 && arms.Weight(A::Land) == 0);
    go({0, false, false}, false, 100);
    CHECK(near(arms.Weight(A::Air), 1) && near(arms.AirSeconds(), 2));
    go({}, false, 15);
    CHECK(arms.Weight(A::Land) > .8f && arms.AirSeconds() == 0 && near(arms.LandSeconds(), .28f));
    go({}, false, 100);
    CHECK(near(arms.Weight(A::Stand), 1));
    arms.Update({}, {1000}, false, 5); // no animations are loaded, and a long frame
    CHECK(near(sum(), 1) && arms.Step() == 0);
    arms.Reset();
    CHECK(arms.Weight(A::Stand) == 1 && arms.Weight(A::Run) == 0);
}

static void eyes() {
    // The bone turned about each axis, and back
    for (int axis = 0; axis < 3; axis++)
        for (float angle : {-.3f, -.01f, 0.f, .02f, .4f}) {
            const int a = (axis + 1) % 3, b = (axis + 2) % 3;
            Matrix bone = identity4x4;
            bone.m[a][a] = bone.m[b][b] = std::cos(angle), bone.m[a][b] = std::sin(angle), bone.m[b][a] = -std::sin(angle);
            bone.m[3][0] = 3, bone.m[3][1] = -2, bone.m[3][2] = 495;
            const EyePose pose = EYES_FromBone(bone, 500);
            CHECK(near(pose.offset[0], 3) && near(pose.offset[1], -2) && near(pose.offset[2], -5));
            for (int i = 0; i < 3; i++) CHECK(near(pose.turn[i], i == axis ? angle : 0));
        }
    {   // Another kind of pose, or none
        Matrix bone = identity4x4;
        bone.m[3][2] = 250;
        CHECK(EYES_FromBone(bone, 500).offset[2] == 0);
        bone.m[3][2] = NAN;
        CHECK(EYES_FromBone(bone, 500).offset[2] == 0);
        bone = identity4x4, bone.m[0][1] = NAN;
        CHECK(EYES_FromBone(bone, 0).turn[2] == 0);
    }
    // Looking along +y with x to the right, and the same 45 degrees down
    const float h = std::sqrt(.5f);
    for (bool down : {false, true}) {
        Matrix view{};
        view.m[0][0] = 1, view.m[3][3] = 1;
        view.m[1][1] = down ? h : 0, view.m[2][1] = down ? h : 1;
        view.m[1][2] = down ? h : 1, view.m[2][2] = down ? -h : 0;
        Vector at{10, 20, 30};
        for (int k = 0; k < 3; k++) view.m[3][k] = -(view.m[0][k] * at.x + view.m[1][k] * at.y + view.m[2][k] * at.z);
        Matrix same = view;
        Vector there = at;
        EYES_Move({}, same, there);
        CHECK(near(there.x, 10) && near(there.y, 20) && near(there.z, 30));
        for (int i = 0; i < 4; i++) for (int k = 0; k < 3; k++) CHECK(near(same.m[i][k], view.m[i][k]));
        EYES_Move({{1, 2, -4}, {}}, same, there); // 1 to the left, 2 back and 4 down, wherever the player looks
        CHECK(near(there.x, 9) && near(there.y, 18) && near(there.z, 26));
        for (int k = 0; k < 3; k++) CHECK(near(same.m[3][k], -(same.m[0][k] * 9 + same.m[1][k] * 18 + same.m[2][k] * 26)) && near(same.m[1][k], view.m[1][k]));
    }
    {   // Turned in the pose: about x, which is to the left, the eyes that look along -y go down. About z, to the left
        Matrix view{};
        view.m[0][0] = view.m[2][1] = view.m[1][2] = view.m[3][3] = 1;
        Matrix pitched = view, turned = view;
        Vector at{};
        EYES_Move({{}, {.1f, 0, 0}}, pitched, at);
        CHECK(near(pitched.m[0][0], 1) && near(pitched.m[1][2], std::cos(.1f)) && near(pitched.m[2][2], -std::sin(.1f)) && near(pitched.m[1][1], std::sin(.1f)));
        EYES_Move({{}, {0, 0, .1f}}, turned, at);
        CHECK(near(turned.m[2][1], 1) && near(turned.m[1][2], std::cos(.1f)) && near(turned.m[0][2], -std::sin(.1f)));
    }
    EyeMovement moves;
    moves.Update({{0, 0, -5}, {}}, 0, .02f);
    CHECK(near(moves.Now().offset[2], -5)); // follows at once
    moves.Update({{0, 0, 9}, {}}, 1, .02f);
    CHECK(near(moves.Now().offset[2], -5)); // but other animations do not make it jump
    float before = -5;
    for (int i = 0; i < 100; i++) {
        moves.Update({{0, 0, 9}, {}}, 1, .02f);
        CHECK(moves.Now().offset[2] >= before && moves.Now().offset[2] - before < 4 && moves.Now().offset[2] <= 9.001f);
        before = moves.Now().offset[2];
    }
    CHECK(near(before, 9));
    moves.Reset();
    CHECK(moves.Now().offset[2] == 0);
}

static void matrices() {
    Segment segments[3]{};
    segments[0].parent = UINT32_MAX, segments[1].parent = 0, segments[2].parent = 1;
    AnimSegment bones[3]{};
    bones[1].trans = {10, 0, 0, 0}, bones[1].rot = {0, 0, 1.5707964f, 0};
    bones[2].trans = {5, 0, 0, 0};
    AnimBuffer pose;
    pose.segments = bones, pose.numSegments = 3;
    Matrix root = identity4x4, out[3];
    root.m[3][2] = 100;
    CHECK(ANIM_PoseMatrices(segments, 3, pose, root, out));
    CHECK(near(out[0].m[3][2], 100) && near(out[1].m[3][0], 10) && near(out[1].m[3][2], 100));
    CHECK(near(out[2].m[3][0], 10) && near(std::fabs(out[2].m[3][1]), 5) && near(out[2].m[3][2], 100)); // turned with its parent
    CHECK(!ANIM_PoseMatrices(segments, 3, {bones, 2}, root, out) && !ANIM_PoseMatrices(segments, 3, {nullptr, 3}, root, out) && !ANIM_PoseMatrices(nullptr, 3, pose, root, out));
    for (uint32_t bad : {1u, 2u, 7u, UINT32_MAX, uint32_t(-2)}) {
        segments[1].parent = bad;
        CHECK(!ANIM_PoseMatrices(segments, 3, pose, root, out));
    }
}

static void spread() {
    auto s = example();
    Weapon w;
    w.Load(3), w.drawn = true;
    CHECK(near(w.Spread(s), .02f));
    w.Trigger(s);
    CHECK(near(w.Spread(s), .06f)); // 4 of 8 more
    w.Update(s, 0, .5f);
    CHECK(near(w.Spread(s), .02f));
    s.interval = 0;
    w.Trigger(s), w.Trigger(s), w.Load(3), w.Trigger(s);
    CHECK(near(w.Spread(s), .1f)); // not over the maximum
    s.spreadMax = s.spreadMin;
    w.Trigger(s), w.Update(s, 0, 1);
    CHECK(near(w.Spread(s), .02f)); // never changes

    CHECK(Weapon::SpreadOf(s, .7f, 0, 0) == 0 && near(Weapon::SpreadOf(s, .7f, .5f, 1), .1f));
    CHECK(near(Weapon::SpreadOf(s, .7f, .9f, 0), .6f) && near(Weapon::SpreadOf(s, .7f, 1, 1), .7f)); // the rings between have no weight
    for (int i = 1; i < 2000; ++i) { // rings without weight at the end are never hit, whatever the sums lose
        const float weights[7] {i * .137f, 0, i * .0531f, .7f, 1.f / i, 0, 0};
        std::copy(weights, weights + 7, s.spreadRings);
        CHECK(Weapon::SpreadOf(s, 7, .99999994f, 0) <= 4);
    }
    std::fill(s.spreadRings, s.spreadRings + 7, 0.f);
    CHECK(std::isfinite(Weapon::SpreadOf(s, .7f, .5f, .5f)));
}

static void parts() {
    BodyPartFactor table[] = {{3, 0, 2.5f}, {9, 0, .5f}};
    GlobalDatabase global{};
    global.numBodyPartFactors = 2, global.bodyPartFactors = table;
    global.headgear4Factor = 1, global.headgear2Factor = 1.75f;
    BodyParts body;
    CHECK(BODY_DamageFactor(body, global, 20, 1) == 1);
    body.ranges = {{3, 14, 44}, {9, 45, 90}, {9, 30, 30}, {7, 0, 5}};
    CHECK(BODY_DamageFactor(body, global, 14, 1) == 2.5f && BODY_DamageFactor(body, global, 44, 1) == 2.5f && BODY_DamageFactor(body, global, 30, 1) == 2.5f); // the first counts
    CHECK(BODY_DamageFactor(body, global, 45, 1) == .5f && BODY_DamageFactor(body, global, 13, 1) == 1 && BODY_DamageFactor(body, global, UINT32_MAX, 1) == 1);
    body.factors = {{3, 0, 5}, {7, 0, 2}};
    CHECK(BODY_DamageFactor(body, global, 20, 1) == 7.5f && BODY_DamageFactor(body, global, 0, 1) == 3 && BODY_DamageFactor(body, global, 50, 1) == .5f);
    body.headgear = 2;
    CHECK(BODY_DamageFactor(body, global, 20, 1) == 1.75f && BODY_DamageFactor(body, global, 50, 1) == .5f && BODY_DamageFactor(body, global, 20, HealthSystem::PlainKill) == 7.5f);
    body.headgear2 = {true, 4};
    CHECK(BODY_DamageFactor(body, global, 20, 1) == 4);
    body.headgear = 6;
    CHECK(BODY_DamageFactor(body, global, 20, 1) == 1);
    body.headgear4 = {true, 0};
    CHECK(BODY_DamageFactor(body, global, 20, 1) == 0);
}

static int malformed;
static void reader() {
    static constexpr uint32_t BASE = 0x500, PARTS = 0x5B0, RANGES = PARTS + 0x18, OWN = RANGES + 0x18, SIZE = OWN + 8;
    auto read = [](bool valid, const std::function<void(Part&)>& change, size_t ranges = 0) {
        Part p{0, 1, std::vector<char>(SIZE)};
        auto real = [&](uint32_t at, float v) { std::memcpy(&p.bytes[at], &v, 4); };
        p.put(0, 0x53 << 16), p.put(4, 0xB00B), p.put(0x5C, 0xFF02);
        p.put(0x4DC, 1), p.local(0x4E0, OWN), p.put(0x4EC, 1), real(0x4F0, 2);
        p.put(BASE + 0xA0, 2), p.local(BASE + 0xA4, PARTS);
        p.put(PARTS, 0xABCD0003), p.put(PARTS + 4, 1), p.local(PARTS + 8, RANGES);
        p.put(PARTS + 0xC, 9), p.put(PARTS + 0x10, 2), p.local(PARTS + 0x14, RANGES + 8);
        p.put(RANGES + 4, 44 << 16 | 14), p.put(RANGES + 0xC, 2 << 16 | 1), p.put(RANGES + 0x14, 90 << 16 | 45);
        p.put(OWN, 3), real(OWN + 4, 5);
        change(p);
        GenericSection generic;
        ResolveSection* handlers[16] = {&generic};
        auto file = build({p});
        drm::Plan plan;
        CHECK(drm::decode(file.data(), file.size(), plan));
        SectionRecord record;
        CHECK(record.load<storage>(plan, file.data(), handlers, 1, [](uint32_t, ResolveSection&, uint32_t) {}));
        const auto address = reinterpret_cast<uintptr_t>(record.get(0)->base());
        BodyParts body;
        body.headgear = 1;
        CHECK(readBodyParts(record, address + BASE, address, body) == valid && body.ranges.size() == ranges);
        malformed += !valid;
        if (!ranges) {
            CHECK(body.factors.empty() && !body.headgear);
            return;
        }
        CHECK(body.Has(3, 14) && body.Has(3, 44) && !body.Has(3, 45) && body.Has(9, 2) && body.Has(9, 45) && !body.Has(9, 3) && !body.Has(4, 14));
        CHECK(body.factors.size() == 1 && body.factors[0].part == 3 && body.factors[0].factor == 5);
        CHECK(body.headgear == 2 && !body.headgear4.own && body.headgear2.own && body.headgear2.factor == 2);
    };
    read(true, [](Part&) {}, 3);
    read(true, [](Part& p) { p.put(0, 3 << 16); }); // the player
    read(true, [](Part& p) { p.put(4, 0); });
    read(false, [](Part& p) { p.put(BASE + 0xA0, 5000); });
    read(false, [](Part& p) { p.put(0x4DC, 2); }); // goes past the end
    read(false, [](Part& p) { p.put(PARTS + 0x10, 9); });
    read(false, [](Part& p) { p.bytes.resize(OWN + 4); }); // not at OWN: on x86 an address outside of the section can be of another resource
}

static void shakes() {
    dtp::CameraShake s{};
    s.kind = 1, s.seconds = 2;
    for (auto* channel : {&s.right, &s.down, &s.forward, &s.angles[0], &s.angles[1], &s.angles[2], &s.angles[3]})
        std::fill_n(channel->samples, 128, uint8_t(127));
    s.forward.amplitude = 10;
    s.forward.samples[0] = 255, s.forward.samples[1] = 0; // from the far end to the near one
    s.forward.samples[127] = 255;
    CameraShakes shakes;
    using Camera = CameraShakes::Camera;
    const auto moved = [&] { Camera c {{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}, {0, 0, 0, 1}}; shakes.Move(c); return c; };
    const auto offset = [&] { return moved().eyes; };
    CHECK(offset().z == 0 && shakes.Start(s));
    CHECK(near(offset().z, 31.605f) && offset().x == 0 && offset().y == 0);
    shakes.Update(1 / 127.f); // half of a sample
    CHECK(std::fabs(offset().z) < 1e-3f);
    shakes.Update(1 / 127.f);
    CHECK(near(offset().z, -31.605f) || std::fabs(offset().z + 31.605f) < 1e-2f);
    CHECK(shakes.Start(s) && std::fabs(offset().z) < 1e-2f); // they add up
    shakes.Update(1);
    CHECK(offset().z == 0);
    shakes.Update(.98f); // the first one is at its end
    CHECK(offset().z > 0);
    shakes.Update(1);
    CHECK(offset().z == 0);
    for (size_t i = 0; i < CameraShakes::most; i++) CHECK(shakes.Start(s));
    CHECK(!shakes.Start(s));
    shakes.Clear();
    CHECK(offset().z == 0);
    auto refuses = [&](auto change) {
        auto other = s;
        change(other);
        CHECK(!shakes.Start(other) && offset().z == 0);
    };
    refuses([](auto& o) { o.kind = dtp::CameraShake::Waves; });
    refuses([](auto& o) { o.seconds = 0; });
    refuses([](auto& o) { o.repeats = 1; });
    refuses([](auto& o) { o.fades = 1; });
    refuses([](auto& o) { o.forward.random[1] = 1; });
    refuses([](auto& o) { o.angles[3].amplitude = 1, o.angles[3].samples[5] = 0; });
    refuses([](auto& o) { o.angles[1].amplitude = 1, o.angles[1].random[0] = 1, o.angles[1].samples[5] = 0; });

    // Turns by 90 degrees, about the axes forward, right and down
    const cdc::Vector right {1, 0, 0, 0}, down {0, 1, 0, 0}, forward {0, 0, 1, 0};
    const auto is = [](const cdc::Vector& a, const cdc::Vector& b, float sign) { return near(a.x, b.x * sign) && near(a.y, b.y * sign) && near(a.z, b.z * sign); };
    for (int i = 0; i < 3; i++) {
        auto turn = s;
        turn.forward.samples[0] = 255, turn.angles[i].amplitude = 90, turn.angles[i].samples[0] = 255;
        CHECK(shakes.Start(turn));
        turn = {}; // it has a copy
        const Camera c = moved();
        if (i == 0) CHECK(is(c.right, down, 1) && is(c.down, right, -1) && is(c.forward, forward, 1));
        if (i == 1) CHECK(is(c.right, right, 1) && is(c.down, forward, 1) && is(c.forward, down, -1));
        if (i == 2) CHECK(is(c.right, forward, -1) && is(c.down, down, 1) && is(c.forward, right, 1));
        CHECK(near(c.eyes.x, c.forward.x * 31.605f) && near(c.eyes.y, c.forward.y * 31.605f) && near(c.eyes.z, c.forward.z * 31.605f)); // pushed along the new axes
        shakes.Clear();
    }
}

static void marks() {
    const dtp::BulletMark kinds[] {{7, 0, 6, -1, 10}, {0, 0, 5, -1, 20}, {3, 0, -1, -1, 20}};
    CHECK(BulletMarks::Find(kinds, 3, 7) == kinds && BulletMarks::Find(kinds, 3, 99) == kinds + 1 && BulletMarks::Find(kinds, 3, 3) == kinds + 2);
    CHECK(!BulletMarks::Find(kinds, 1, 99) && !BulletMarks::Find(nullptr, 0, 0));
    BulletMarks marks;
    CHECK(!marks.Add(kinds[2], {}, {0, 0, 1, 0}, 1, 0) && !marks.Add(kinds[0], {}, {}, 1, 0) && marks.All().empty());
    auto dot = [](const cdc::Vector& a, const cdc::Vector& b) { return a.x * b.x + a.y * b.y + a.z * b.z; };
    for (cdc::Vector n : {cdc::Vector{0, 0, 1, 0}, {0, 0, -1, 0}, {1, 0, 0, 0}, {0, -1, 0, 0}, {.6f, 0, .8f, 0}, {.48f, .6f, .64f, 0}})
        for (float turn : {0.f, .3f, .9f})
            for (float size : {0.f, 1.f}) {
                CHECK(marks.Add(kinds[0], {1, 2, 3, 1}, n, size, turn));
                const auto& m = marks.All().back();
                const float side = size ? 10.f : 5.f;
                CHECK(m.picture == 6 && m.center.y == 2 && near(dot(m.across, n) / side, 0) && near(dot(m.along, n) / side, 0));
                CHECK(near(dot(m.across, m.along) / side, 0) && near(dot(m.across, m.across) / side / side, 1) && near(dot(m.along, m.along) / side / side, 1));
            }
    marks.Clear();
    for (size_t i = 0; i < BulletMarks::most + 2; i++) CHECK(marks.Add(kinds[1], {float(i), 0, 0, 1}, {0, 0, 1, 0}, 1, 0));
    CHECK(marks.All().size() == BulletMarks::most && marks.All().front().center.x == 2 && marks.All().back().center.x == BulletMarks::most + 1);
}

static void particles() {
    dtp::HitEffects effects{};
    effects.choices[0] = {0x2001 | 7 << 4, {}, 70}, effects.choices[1] = {0x2001 | 0x21 << 4, {}, 71};
    effects.choices[2].bits = dtp::HitEffects::end, effects.choices[3] = {0x2001 | 9 << 4, {}, 72};
    CHECK(HitParticles::Find(effects, 7) == 70 && HitParticles::Find(effects, 0x21) == 71);
    CHECK(!HitParticles::Find(effects, 9) && !HitParticles::Find(effects, 0));

    const auto middle = [] { return .5f; };
    dtp::ParticleKind k{};
    k.count = 3, k.life = 30, k.radius = 4, k.innerRadius = 2, k.shape = dtp::ParticleKind::Circle, k.offset[2] = 5;
    k.velocity[2] = 10, k.acceleration[2] = -1;
    k.size0 = 2, k.size1 = 6, k.size2 = -1, k.size3 = -1, k.colorTimes[0] = 50, k.colorTimes[1] = 100, k.sizeTimes[0] = -1, k.sizeTimes[1] = -1;
    k.colors[0][0] = 128, k.colors[0][3] = 64, k.colors[1][3] = 128;
    k.columns = 4, k.rows = 1, k.firstTile = 1, k.stretch[0] = 2, k.stretch[1] = k.stretch[2] = k.stretch[3] = 4;
    HitParticles p;
    p.Start(k, {100, 0, 0, 1}, {1, 0, 0, 0}, middle); // a wall that faces x
    CHECK(p.All().size() == 3);
    const auto& first = p.All()[0];
    CHECK(near(first.position.x, 105) && near(std::hypot(first.position.y, first.position.z), 3) && first.tile == 2);
    CHECK(near(first.velocity.x, 10) && near(first.velocity.y, 0) && near(first.velocity.z, 0));
    CHECK(near(first.Now().width, 2) && near(first.Now().height, 2) && near(first.Now().color[0], 1) && near(first.Now().color[3], .5f));
    const float z = first.position.z;
    p.Update(.25f, middle); // 7.5 frames of 30, half way to the second key
    CHECK(near(first.position.x, 180) && std::fabs(first.position.z - z + 28.125f) < 1e-3f && near(first.velocity.z, -7.5f)); // down in the world
    CHECK(near(first.Now().width, 4) && near(first.Now().color[0], .5f) && near(first.Now().color[3], .75f));
    p.Update(.5f, middle);
    CHECK(near(first.Now().width, 6) && near(first.Now().color[3], .5f)); // the size stays, the color goes on
    p.Update(.3f, middle);
    CHECK(p.All().empty());

    // The steps do not matter, and speeds change over the life
    const dtp::ParticleKind::SpeedKey speeds[] {{0, 1}, {50, 0}};
    k.count = 1, k.radius = k.innerRadius = 0, k.acceleration[2] = 0, k.speeds = speeds, k.numSpeeds = 2, k.facing = dtp::ParticleKind::FollowsPath;
    for (int steps : {1, 5, 14}) {
        p.Start(k, {}, {0, 0, 1, 0}, middle);
        CHECK(near(p.All()[0].Now().height, 4) && near(p.All()[0].Now().width, 2));
        for (int i = 0; i < steps; i++) p.Update(.5f / steps, middle);
        CHECK(std::fabs(p.All()[0].position.z - 5 - 75) < 1e-3f);
        p.Update(.4f, middle);
        CHECK(std::fabs(p.All()[0].position.z - 5 - 75) < 1e-3f); // stands still
        p.Clear();
    }

    // Some go on for a while, one every four frames
    k.emitFrames = 20, k.count = -4, k.life = 1000;
    p.Start(k, {}, {0, 0, 1, 0}, middle);
    CHECK(p.All().empty());
    p.Update(.2f, middle);
    CHECK(p.All().size() == 1);
    for (int i = 0; i < 60; i++) p.Update(1 / 60.f, middle);
    CHECK(p.All().size() == 5 || p.All().size() == 4);
    k.emitFrames = 0, k.count = 5000;
    p.Start(k, {}, {0, 0, -1, 0}, middle);
    CHECK(p.All().size() == HitParticles::most);
    p.Clear();
    p.Start(k, {}, {}, middle); // no direction
    CHECK(p.All().empty());
}

// Those of objects, which can move and go away
static dtp::ParticleKind::Marker marker(int16_t value) {
#ifdef ICARUS_NATIVE_RESOURCES
    return {0, uint32_t(int32_t(value))};
#else
    static int16_t values[16];
    static int count = 0;
    int16_t& at = values[count++ % 16] = value;
    return {0, uint32_t(uintptr_t(&at))};
#endif
}

static void objectParticles() {
    constexpr int16_t none = dtp::ParticleKind::Marker::none;
    const auto middle = [] { return .5f; };
    cdc::Matrix object = identity4x4, spout = identity4x4;
    object.m[0][0] = object.m[1][1] = 0, object.m[0][1] = 1, object.m[1][0] = -1; // x is the y of the world
    object.m[3][0] = 100;
    spout.m[3][2] = 50;
    bool exists = true;
    const HitParticles::Places places = [&](uint32_t owner, int16_t marker, cdc::Matrix& place) {
        CHECK(owner == 9 || owner == 8);
        place = marker ? spout : object;
        return exists;
    };
    dtp::ParticleKind k{};
    k.count = 1, k.life = 1000, k.emitFrames = -1, k.offset[0] = 5, k.velocity[0] = 2, k.id = 69, k.group = 70, k.shape = dtp::ParticleKind::Circle;
    k.start = marker(0), k.attached = marker(none), k.turnsPlace = marker(none), k.turnsSpeed = marker(none);
    HitParticles p;

    // In the axes of the world, as long as it is not ended
    p.Start(k, 9, 0, middle, places);
    CHECK(p.All().empty());
    for (int i = 0; i < 100; i++) p.Update(.1f, middle, places);
    CHECK(p.All().size() == 300 || p.All().size() == 299);
    CHECK(near(p.All().back().position.x, 105) && near(p.All().back().position.y, 0) && near(p.All().back().velocity.x, 2));
    const float x = p.All()[0].position.x;
    object.m[3][0] = 500; // what is in the air does not follow
    p.Update(1 / 30.f, middle, places);
    CHECK(std::fabs(p.All()[0].position.x - x - 2) < 1e-2f && near(p.All().back().position.x, 505));
    const size_t count = p.All().size();
    p.EndEmitters(9, 68), p.EndEmitters(8, 69);
    p.Update(1 / 30.f, middle, places);
    CHECK(p.All().size() == count + 1);
    p.EndEmitters(9, 69);
    p.Update(1 / 30.f, middle, places);
    CHECK(p.All().size() == count + 1);
    p.RemoveGroup(69);
    CHECK(p.All().size() == count + 1);
    p.RemoveGroup(70);
    CHECK(p.All().empty());

    // From a marker, in the axes of the object
    k.emitFrames = 0, k.turnsPlace = k.turnsSpeed = marker(0);
    p.Start(k, 9, -2, middle, places);
    CHECK(near(p.All()[0].position.x, 0) && near(p.All()[0].position.y, 5) && near(p.All()[0].position.z, 50));
    CHECK(near(p.All()[0].velocity.y, 2) && near(p.All()[0].right.y, 1));
    k.start = marker(-2); // that of the kind
    p.Start(k, 9, 0, middle, places);
    CHECK(near(p.All()[1].position.z, 50));
    p.Clear();

    // Attached ones move along with it
    k.attached = marker(0), k.acceleration[0] = 1;
    p.Start(k, 9, 0, middle, places);
    CHECK(near(p.All()[0].position.x, 500) && near(p.All()[0].position.y, 5) && near(p.All()[0].velocity.y, 2));
    object.m[3][0] = 700;
    p.Update(2 / 30.f, middle, places);
    CHECK(std::fabs(p.All()[0].position.x - 700) < 1e-3f && std::fabs(p.All()[0].position.y - 11) < 1e-3f && near(p.All()[0].velocity.y, 4));

    // Without the object they end, and others stay
    k.attached = marker(none), k.emitFrames = -1;
    p.Start(k, 9, 0, middle, places), p.Start(k, 8, 0, middle, places);
    p.Update(1 / 30.f, middle, places);
    CHECK(p.All().size() == 3);
    exists = false;
    p.Update(1 / 30.f, middle, places);
    CHECK(p.All().size() == 2);
    exists = true;
    p.Update(1, middle, places);
    CHECK(p.All().size() == 2);
    k.emitFrames = 0;
    exists = false;
    p.Start(k, 9, 0, middle, places);
    CHECK(p.All().size() == 2);
    exists = true;

    // Teardown removes attached particles even if the owner ID is immediately reused.
    p.Clear();
    k.emitFrames = 0, k.attached = marker(0);
    p.Start(k, 9, 0, middle, places);
    k.attached = marker(none);
    p.Start(k, 9, 0, middle, places);
    p.RemoveOwner(9);
    p.RemoveOwner(0); // zero marks particles that are already in world space
    CHECK(p.All().size() == 1 && p.All()[0].owner == 0);
    p.Clear();
    p.Start(k, 8, 0, middle, places);
    p.Start(k, 8, 0, middle, places);

    // Before the file is unloaded
    dtp::ParticleKind two[2] {k, k};
    two[1].emitFrames = -1;
    p.Start(two[0], 9, 0, middle, places), p.Start(two[1], 9, 0, middle, places);
    CHECK(p.All().size() == 3);
    p.Forget(two, 2);
    p.Update(1, middle, places);
    CHECK(p.All().size() == 2);
}

static void lights() {
    LightList list;
    const auto stays = [](uint32_t) { return false; };
    list.Start(1, 5, .5f, 1000), list.Start(2, 6, .4f, 1000);
    list.Update(1400, stays);
    CHECK(list.All().size() == 2);
    list.Update(1401, stays);
    CHECK(list.All().size() == 1 && list.All()[0].owner == 1 && list.All()[0].data == 5);
    list.Update(1401, [](uint32_t owner) { return owner == 1; });
    CHECK(list.All().empty());
    list.Start(1, 5, NAN, 0);
    list.Update(1, stays);
    CHECK(list.All().empty());
    for (uint32_t i = 0; i < 12; i++) list.Start(i, 5, 1, 0);
    CHECK(list.All().size() == LightList::most && list.All()[0].owner == 2);
}

static void startupEffects() {
    const uint16_t events[] {
        0x2001, 0, 2, 0, 0x32, 0, 11, 0, // a different event
        0x2011, 0, 1, 0, 0x32, 0, 12, 0, // filtered variant
        0x2001, 0, 1, 0, 0x32, 0, 13, 1,
        0xFFFF, 0,
        0x2001, 0, 1, 0, 0x32, 0, 14, 0,
    };
    std::vector<uint32_t> started;
    const auto start = [&](uint32_t id) { started.push_back(id); };
    VisitStartupEffects(events, sizeof(events), start);
    CHECK(started.size() == 1 && started[0] == 0x1000D);
    started.clear();
    VisitStartupEffects(events, 23 * sizeof(uint16_t), start);
    CHECK(started.empty());
}

int main() {
    startupEffects();
    lights();
    particles();
    objectParticles();
    shakes();
    marks();
    rounds(), automatic();
    motion();
    movement();
    eyes();
    matrices();
    spread();
    parts();
    reader();
    std::printf("%zu-bit weapon passed, %d malformed objects\n", sizeof(void*) * 8, malformed);
}
