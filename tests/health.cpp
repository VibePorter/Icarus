#include "render.h"
#include "cdcResource/CharacterData.h"
#include "cdcResource/GenericSection.h"
#include <cmath>
#include <functional>

#include "game/Actor/EnergySystem.h"

using H = HealthSystem;
static bool near(float a, float b) { return std::fabs(a - b) < 1e-3f; }

static HealthData example() {
    HealthData d;
    d.max = 200, d.lowPercent = 40, d.maxExtra = 50;
    d.regenerates = true, d.regenDelay = 6, d.regenTime = 20;
    d.fallMin = 1000, d.fallLethal = 2000, d.numFall = 3;
    d.fall[0] = NAN, d.fall[1] = .25f, d.fall[2] = 1;
    return d;
}

static void rules() {
    H none;
    CHECK(!none.IsSetUp() && !none.IsDead() && none.Damage(5, 0) == H::Nothing && none.Kill(0) == H::Nothing && none.Land(1e6f) == H::Nothing);
    none.Heal(5), none.Update(1);
    CHECK(none.Total() == 0);

    H p;
    p.Setup(example(), true);
    CHECK(p.Total() == 200 && p.Fraction() == 1 && !p.IsLow() && !p.IsDead());
    CHECK(p.Damage(-5, 0) == H::Nothing && p.Damage(NAN, 0) == H::Nothing && p.Damage(5, H::NoDamage1) == H::Nothing && p.Damage(5, H::NoDamage2) == H::Nothing && p.Total() == 200);
    CHECK(p.Damage(130, 0) == H::Hurt && p.Total() == 70 && p.IsLow());
    p.Update(5), p.Damage(10, 0), p.Update(5.9f); // damage starts the wait again
    CHECK(p.Total() == 60);
    p.Update(.2f), p.Update(2);
    CHECK(near(p.Total(), 80) && !p.IsLow());
    p.Update(100);
    CHECK(p.Total() == 200);
    p.Heal(30); // over the maximum, but not without end
    CHECK(p.Total() == 230 && p.Fraction() == 1);
    p.Heal(30);
    CHECK(p.Total() == 250);
    CHECK(p.Damage(20, 0) == H::Hurt && p.Total() == 230 && p.Damage(40, 0) == H::Hurt && p.Total() == 190);
    CHECK(p.Damage(10, 7) == H::Hurt && p.Total() == 180 && !p.IsUnconscious()); // the player is never knocked out

    p.invulnerable = true;
    CHECK(p.Damage(1e6f, 0) == H::Nothing && p.Kill(0) == H::Nothing && p.Land(5000) == H::Nothing);
    p.invulnerable = false, p.immortal = true;
    CHECK(p.Damage(1e6f, 0) == H::Hurt && near(p.Total(), .1f) && p.Kill(0) == H::Hurt && !p.IsDead());
    p.immortal = false;
    CHECK(p.Damage(1, 0) == H::Died && p.IsDead() && p.Total() == 0);
    CHECK(p.Damage(1, 0) == H::Nothing && p.Kill(0) == H::Nothing); // only once
    p.Heal(50), p.Update(100);
    CHECK(p.IsDead());
    p.HealBase(50);
    CHECK(p.IsDead());
    p.Restore();
    CHECK(p.Total() == 200 && !p.IsDead());
    p.Damage(50, 0), p.HealBase(NAN), p.HealBase(20);
    CHECK(near(p.Total(), 170));
    p.HealBase(100); // nothing above the maximum
    CHECK(p.Total() == 200 && p.Extra() == 0);
}

static void energy() {
    EnergyValues v;
    EnergySystem e;
    CHECK(e.Get() == 0 && !e.FullCells(v) && e.InCell(v) == 0 && e.IsCellLow(v) && !e.Use(1) && e.Use(0));
    e.Start(v);
    CHECK(e.Get() == 100 && e.FullCells(v) == 1 && near(e.InCell(v), 50) && !e.IsCellLow(v)); // a full cell is in use
    CHECK(!e.Use(101) && !e.Use(NAN) && e.Use(-5) && e.Get() == 100);
    CHECK(e.Use(30) && near(e.Get(), 70) && e.FullCells(v) == 1 && near(e.InCell(v), 20) && e.IsCellLow(v));
    e.Update(5, v); // not yet
    CHECK(near(e.Get(), 70));
    e.Update(1, v), e.Update(2, v);
    CHECK(near(e.Get(), 79));
    e.Update(100, v);
    CHECK(near(e.Get(), 100));
    e.Use(60), e.Update(6, v); // one second of it after the wait
    CHECK(near(e.Get(), 43) && !e.FullCells(v));
    e.Update(100, v); // one cell at a time
    CHECK(near(e.Get(), 50));
    e.Update(100, v); // the second one fills up too, but not on the last difficulty
    CHECK(near(e.Get(), 100));
    v.hardest = true;
    e.Use(50), e.Update(100, v), e.Update(100, v);
    CHECK(near(e.Get(), 50) && !e.FullCells(v) && near(e.InCell(v), 50));
    e.Add(v.pointsPerCell - e.InCell(v) + 10, v), e.Add(-5, v), e.Add(5, v), e.Add(NAN, v);
    CHECK(near(e.Get(), 60) && e.FullCells(v) == 1);
    e.Add(1e9f, v);
    CHECK(e.Get() == 100);
    e.Empty();
    CHECK(e.Get() == 0);
    v.rate = 0; // while the augmentations fail
    e.Update(100, v), e.Update(NAN, v), e.Update(-1, v);
    CHECK(e.Get() == 0);
    e.Fill(v);
    v.pointsPerCell = 0;
    CHECK(!e.FullCells(v) && !e.IsCellLow(v));
}

static void falling() {
    H p;
    p.Setup(example(), true);
    CHECK(p.Land(0) == H::Nothing && p.Land(999) == H::Nothing && p.Land(1000) == H::Nothing && p.Land(1200) == H::Nothing && p.Land(NAN) == H::Nothing);
    CHECK(p.Land(1500) == H::Hurt && near(p.Total(), 150)); // a quarter of the maximum
    CHECK(p.Land(2000) == H::Died);

    FallHeight fall;
    CHECK(fall.Update(true, 100) == 0 && fall.Update(false, 90) == 0 && fall.Update(false, 120) == 0 && fall.Update(false, 40) == 0); // a jump first
    CHECK(fall.Update(true, 20) == 100 && fall.Update(true, 10) == 0);
    fall.Update(false, 500), fall.Reset();
    CHECK(fall.Update(true, 0) == 0);
    fall.Update(false, 0);
    CHECK(fall.Update(true, 50) == 0); // up
}

static void people() {
    H n;
    n.Setup(example(), false, 30);
    CHECK(n.Total() == 30 && n.Damage(20, 7) == H::Hurt && n.Total() == 30 && n.Damage(10, 0x12) == H::KnockedOut && n.IsUnconscious() && !n.IsDead());
    CHECK(n.Damage(10, 7) == H::Nothing && n.Kill(0x11) == H::Nothing && n.Kill(H::PlainKill) == H::Died && !n.IsUnconscious());
    n.Setup(example(), false, 30);
    CHECK(n.Kill(0x1A) == H::KnockedOut && n.Damage(30, 0) == H::Died);
    n.Setup(example(), false, 0); // is dead from the start
    CHECK(n.IsDead());
    n.Setup(example(), false, -1, true, false);
    CHECK(n.Total() == 200 && n.invulnerable && !n.immortal);
    auto d = example();
    d.immortal = true;
    n.Setup(d, false);
    CHECK(!n.invulnerable && n.immortal);
}

static void factors() {
    auto d = example();
    for (uint32_t i = 0; i < 27; ++i) d.resistances[i] = float(i);
    const uint32_t words[] = {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 99, 15, 16, 26, 17, 18, 19, 20, 21, 22, 23, 24, 99, 25}; // table at 0x6E8A58
    for (uint32_t type = 0; type < 29; ++type) CHECK(d.Resistance(type) == (words[type] == 99 ? 1 : float(words[type])));
    CHECK(d.Resistance(29) == 1 && d.Resistance(UINT32_MAX) == 1);
    H p;
    p.Setup(d, true);
    CHECK(p.Damage(100, 0) == H::Nothing && p.Damage(10, 2) == H::Hurt && p.Total() == 180);

    d = example();
    d.toughWhenLow = true, d.toughPercent = 50, d.toughReduction = 80, d.numTough = 2;
    d.tough[0] = 1, d.tough[1] = 0; // full at nothing, gone at half
    p.Setup(d, true, 50);
    CHECK(p.Damage(10, 0) == H::Hurt && near(p.Total(), 50 - 10 * .6f));

    H::difficulty = {0, .5f, 2, .5f, 2, {}};
    p.Setup(example(), true), p.Damage(100, 0);
    H n;
    n.Setup(example(), false), n.Damage(50, 0);
    CHECK(near(p.Total(), 150) && near(n.Total(), 100));
    p.Update(3), p.Update(1), n.Update(3), n.Update(1);
    CHECK(near(p.Total(), 170) && near(n.Total(), 100)); // the player waits half as long and gets twice as much
    H::difficulty = {0, 0, 0, 0, 1, {}}; // no factors
    p.Restore(), p.Damage(100, 0);
    CHECK(near(p.Total(), 100));
    H::difficulty = {0, 1, 1, 1, 1, {}};
}

static int malformed;
static void rigReader() {
    constexpr uint32_t TUNE=0x400, VARIANTS=0x100, BODY0=0x200, BODY1=0x320, SIZE=0x800;
    auto fixture = [=] {
        Part p{0, 1, std::vector<char>(SIZE)};
        p.put(TUNE,0x53u<<16), p.put(TUNE+4,0xB00B);
        p.put(0x5C,2), p.local(0x60,VARIANTS);
        p.local(VARIANTS+0x34,BODY0), p.put(VARIANTS+0x38,2);
        p.local(VARIANTS+0x5C+0x34,BODY1), p.put(VARIANTS+0x5C+0x38,1);
        p.put(VARIANTS+4,0x42AA0000), p.put(VARIANTS+0xC,0x3FA00000);
        p.put(VARIANTS+0x2C,0x40000000);
        p.put(VARIANTS+0x10,1), p.put(VARIANTS+0x14,0x3D000000), p.put(VARIANTS+0x18,0x3E800000), p.put(VARIANTS+0x28,7);
        p.put(VARIANTS+0x30,1), p.put(VARIANTS+0x3C,0x40800000), p.put(VARIANTS+0x40,0x3F400000);
        p.put(VARIANTS+0x44,0x3E000000), p.put(VARIANTS+0x48,0x3D800000), p.put(VARIANTS+0x4C,0x3F000000);
        p.put(TUNE+0x3A4+2*4,1);
        p.put(TUNE+0x3A4+5*4,2), p.put(TUNE+0x3A4+6*4,1);
        p.put(TUNE+0x3A4+7*4,3), p.put(TUNE+0x3A4+8*4,0);
        p.put(BODY0+4,1u | (0xFFFFu<<16)), p.put(BODY0+0x14,0xFFFF), p.put(BODY0+0x24,~0u);
        p.put(BODY0+0x84+4,12u | (14u<<16)), p.put(BODY0+0x84+0x14,13), p.put(BODY0+0x84+0x24,0);
        p.put(BODY0+0x84+0x28,0x40400000), p.put(BODY0+0x84+0x2C,0x41200000);
        p.put(BODY0+0x84+0x34,0x40A00000), p.put(BODY0+0x84+0x40,2);
        p.put(BODY0+0x84+0x38,0x3F800000), p.put(BODY0+0x84+0x3C,0x3F000000);
        p.put(BODY0+0x84+0x80,1);
        p.put(BODY0+0x84+0x44,0x40800000), p.put(BODY0+0x84+0x50,0x3F800000);
        p.put(BODY0+0x84+0x68,0xC1F00000), p.put(BODY0+0x84+0x6C,0x41F00000);
        p.put(BODY1+4,7u | (0xFFFFu<<16)), p.put(BODY1+0x14,0xFFFF), p.put(BODY1+0x24,~0u);
        float offset = 11.5f;
        std::memcpy(&p.bytes[BODY0+0x84+8], &offset, 4);
        return p;
    };
    auto check = [&](Part p, bool valid, bool hasRig = true) {
        GenericSection generic;
        ResolveSection* handlers[16] = {&generic};
        auto file = build({p});
        drm::Plan plan;
        CHECK(drm::decode(file.data(), file.size(), plan));
        SectionRecord record;
        CHECK(record.load<storage>(plan, file.data(), handlers, 1, [](uint32_t, ResolveSection&, uint32_t) {}));
        const uintptr_t start = reinterpret_cast<uintptr_t>(record.get(0)->base());
        RagdollRig rig;
        CHECK(readRagdollRig(record,start+TUNE,rig)==valid);
        if (hasRig) {
            CHECK(rig.variants.size()==2 && rig.variants[0].bodies.size()==2 && rig.variants[1].bodies.size()==1);
            const auto& body=rig.variants[0].bodies[1];
            CHECK(body.bone==12 && body.startBone==14 && body.endBone==13 && body.parent==0 && body.startOffset.x==11.5f);
            CHECK(body.mass==3.f && body.radius==10.f && body.secondRadius==5.f && body.joint==2);
            CHECK(body.bodyParameter38==1.f && body.bodyParameter3C==0.5f && body.flags80==1);
            CHECK(body.jointOffset.x==4.f && body.jointAxisA.x==1.f);
            CHECK(body.angles[0]==-30.f && body.angles[1]==30.f);
            CHECK(rig.variants[0].massScale==85.f && rig.variants[0].radiusScale==1.25f && rig.choices[2]==1);
            CHECK(rig.variants[0].inertiaScale==2.f);
            const auto& v=rig.variants[0];
            CHECK(v.sleeps && v.sleepAngularSpeed==.03125f && v.sleepLinearSpeed==.25f && v.passes==7 && v.bodiesPlaceBones);
            CHECK(v.jointForceScale==4.f && v.frictionScale==.75f && v.angularSoftness==.125f && v.linearSoftness==.0625f && v.warmStart==.5f);
            CHECK(!rig.variants[1].sleeps && !rig.variants[1].bodiesPlaceBones);
            CHECK(rig.DefaultVariant(true)==&rig.variants[1] && rig.DefaultVariant(false)==&rig.variants[0]);
            CHECK(rig.DefaultVariant(false,2)==&rig.variants[1] && rig.DefaultVariant(false,3)==&rig.variants[0]);
        } else CHECK(rig.variants.empty());
    };
    check(fixture(),true);
    auto p=fixture(); p.put(0x5C,0); check(p,true,false);
    p=fixture(); p.put(0x5C,17); check(p,false,false);
    p=fixture(); p.put(VARIANTS+0x38,25); check(p,false,false);
    p=fixture(); p.put(BODY0+0x84+0x24,1); check(p,false,false);
    p=fixture(); p.put(BODY0+0x84+4,513); check(p,false,false);
    p=fixture(); p.put(BODY0+0x84+8,0x7F800000); check(p,false,false);
    p=fixture(); p.put(BODY0+0x84+0x40,5); check(p,false,false);
    p=fixture(); p.put(BODY0+0x84+0x68,0x7F800000); check(p,false,false);
    p=fixture(); p.put(BODY0+0x84+0x50,0x7F800000); check(p,false,false);
    for (uint32_t offset : {0x14u,0x18u,0x3Cu,0x40u,0x44u,0x48u,0x4Cu})
        p=fixture(), p.put(VARIANTS+offset,0x7F800000), check(p,false,false);
}
static void readers() {
    static constexpr uint32_t AT = 0x2A0, BASE = 0x360, TABLE = 0x390, SIZE = TABLE + 27 * 4;
    auto read = [&](bool valid, const std::function<void(Part&)>& change, const std::function<void(const HealthData&)>& expect = {}, uint32_t tuneAt = 0) {
        Part p{0, 1, std::vector<char>(SIZE)};
        auto real = [&](uint32_t at, float v) { std::memcpy(&p.bytes[at], &v, 4); };
        p.put(0, 0x53 << 16 | 9), p.put(4, 0x1234B00B);
        p.put(AT, 0xF3), p.put(AT + 4, 0xF2), real(AT + 8, 100), p.put(AT + 0xC, 0xFFFF0028), real(AT + 0x14, 90);
        p.put(AT + 0x20, 60 << 16 | 40), p.put(AT + 0x24, 0xABCD0010), real(AT + 0x28, 1), real(AT + 0x64, 2);
        real(AT + 0x68, 6.5f), real(AT + 0x6C, 25), real(AT + 0x70, 1580), real(AT + 0x74, 2528), p.put(AT + 0x78, 16), real(AT + 0x7C, 3), real(AT + 0xB8, 4);
        p.local(BASE + 0x2C, TABLE);
        for (uint32_t i = 0; i < 27; ++i) real(TABLE + i * 4, float(i) + .5f);
        change(p);
        GenericSection generic;
        ResolveSection* handlers[16] = {&generic};
        auto file = build({p});
        drm::Plan plan;
        CHECK(drm::decode(file.data(), file.size(), plan));
        SectionRecord record;
        CHECK(record.load<storage>(plan, file.data(), handlers, 1, [](uint32_t, ResolveSection&, uint32_t) {}));
        const auto address = reinterpret_cast<uintptr_t>(record.get(0)->base());
        HealthData d;
        d.max = 7;
        CHECK(readHealth(record, address + BASE, address + tuneAt, d) == valid);
        if (!valid) {
            CHECK(d.max == 0);
            ++malformed;
        }
        if (expect) expect(d);
    };
    auto empty = [](const HealthData& d) { CHECK(d.max == 0); };
    read(true, [](Part&) {}, [](const HealthData& d) {
        CHECK(d.toughWhenLow && d.regenerates && !d.invulnerable && d.immortal && d.max == 100 && d.lowPercent == 40 && d.maxExtra == 90);
        CHECK(d.toughPercent == 40 && d.toughReduction == 60 && d.numTough == 16 && d.tough[0] == 1 && d.tough[15] == 2);
        CHECK(d.regenDelay == 6.5f && d.regenTime == 25 && d.fallMin == 1580 && d.fallLethal == 2528 && d.numFall == 16 && d.fall[0] == 3 && d.fall[15] == 4);
        CHECK(d.resistances[0] == .5f && d.resistances[26] == 26.5f);
    });
    read(true, [](Part& p) { p.put(0, 3 << 16); }, [](const HealthData& d) { CHECK(d.max == 100); }); // the player
    read(true, [](Part& p) { p.put(0, 2 << 16); }, empty); // other objects
    read(true, [](Part& p) { p.put(4, 7); }, empty);
    read(true, [](Part& p) { p.fixups[0].clear(), p.put(BASE + 0x2C, 0); }, [](const HealthData& d) { CHECK(d.max == 100 && d.resistances[3] == 1); });
    read(false, [](Part& p) { p.put(AT + 0x24, 17); });
    read(false, [](Part& p) { p.put(AT + 0x78, 17); });
    read(false, [](Part& p) { p.put(AT + 8, 0x7F800000); });
    read(false, [](Part& p) { p.put(AT + 8, 0xBF800000); });
    read(false, [](Part& p) { p.bytes.resize(SIZE - 4); });
    read(false, [](Part& p) { p.put(SIZE - 8, 0x53 << 16), p.put(SIZE - 4, 0xB00B); }, {}, SIZE - 8); // ends too early

    // The flag of the sex, which is in the same data
    for (int kind = 0; kind < 6; ++kind) {
        Part p{0, 1, std::vector<char>(kind == 5 ? 0x14 : 0x20)};
        p.put(0, (kind == 1 ? 3 : 0x53) << 16 | 1), p.put(4, kind == 2 ? 7 : 0x1234B00B);
        if (kind < 5) p.put(0x14, kind == 3 ? 0 : kind == 4 ? 2 : 1);
        GenericSection generic;
        ResolveSection* handlers[16] = {&generic};
        auto file = build({p});
        drm::Plan plan;
        CHECK(drm::decode(file.data(), file.size(), plan));
        SectionRecord record;
        CHECK(record.load<SectionRecord::Storage::NativeTable>(plan, file.data(), handlers, 1, [](uint32_t, ResolveSection&, uint32_t) {}));
        CHECK(readSex(record, reinterpret_cast<uintptr_t>(record.get(0)->base())) == (kind == 0));
    }
}

static void fallsAndLosses() {
    FallHeight fall;
    CHECK(fall.Now(5) == 0);
    fall.Update(false, 100);
    CHECK(fall.Now(30) == 70 && fall.Now(130) == 0);
    fall.Update(false, 120);
    CHECK(fall.Now(30) == 90 && fall.Update(true, 20) == 100 && fall.Now(0) == 0);
    EnergySystem energy;
    energy.Add(10, {});
    energy.Lose(4), energy.Lose(-1);
    CHECK(energy.Get() == 6);
    energy.Lose(7);
    CHECK(energy.Get() == 0);
}

int main() {
    rigReader();
    fallsAndLosses();
    rules();
    energy();
    falling();
    people();
    factors();
    readers();
    std::printf("%zu-bit health passed, %d malformed objects\n", sizeof(void*) * 8, malformed);
}
