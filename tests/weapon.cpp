#include "render.h"
#include "cdcResource/CharacterData.h"
#include "cdcResource/GenericSection.h"
#include "game/Weapon/Weapon.h"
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
    s.spreadRings[0] = s.spreadRings[6] = 0;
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
    read(false, [](Part& p) { p.bytes.resize(OWN); });
}

int main() {
    rounds();
    spread();
    parts();
    reader();
    std::printf("%zu-bit weapon passed, %d malformed objects\n", sizeof(void*) * 8, malformed);
}
