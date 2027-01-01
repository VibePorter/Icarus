#include "render.h"
#include "cdcFile/FileHelpers.h"
#include "cdcResource/GenericSection.h"
#include "cdcWorld/IntroExtraDataConvert.h"
#include <functional>

char *cdc::FSHelper_ReadFile(const char*) { return nullptr; }

using Extra = NativeIntroExtraData;

// Blocks fill the section, the last billboard ends it
constexpr uint32_t LENS = 0, DEFERRED = 0x16C, LENSBOARDS = 0x288, DEFERREDBOARDS = 0x318, SIZE = 0x360, THING = 61;

static Part fixture() {
    Part p{0, 0x891, std::vector<char>(SIZE)};
    for (uint32_t at = 0; at < SIZE; at += 4) p.put(at, 0x3C010000 | at); // also a valid float
    for (uint32_t i = 0; i < 4; ++i) p.byId(LENS + 0xE0 + i * 4, 0, i ? THING : 999), p.byId(DEFERRED + 0x64 + i * 4, 0, i ? THING : 999);
    p.byId(LENS + 0xF0, 0, THING), p.byId(DEFERRED + 0xDC, 0, THING);
    p.put(LENS + 4, 2), p.local(LENS + 8, LENSBOARDS);
    p.put(DEFERRED + 0x114, 1), p.local(DEFERRED + 0x118, DEFERREDBOARDS);
    for (uint32_t at : {LENS + 0x124, LENS + 0x134, LENS + 0x140, DEFERRED + 0x8C, DEFERRED + 0x98, LENSBOARDS + 0x44, LENSBOARDS + 0x8C, DEFERREDBOARDS + 0x44,
                        LENSBOARDS + 0x40, LENSBOARDS + 0x88, DEFERREDBOARDS + 0x40})
        p.put(at, 1); // bool
    p.byId(LENSBOARDS, 0, THING), p.byId(LENSBOARDS + 0x48, 0, 999), p.byId(DEFERREDBOARDS, 0, THING);
    return p;
}

#define SAME(object, member, at) CHECK(!std::memcmp(&(object).member, bytes + (at), sizeof((object).member)))
static void check(const Billboard& b, const char* bytes, uint32_t at, const void* material) {
    CHECK((const void*)b.material == material && b.depthFuncLE);
    SAME(b, u0, at + 4);
    SAME(b, v1, at + 0x10);
    SAME(b, color, at + 0x14);
    SAME(b, mode, at + 0x18);
    SAME(b, mode0, at + 0x1C);
    SAME(b, mode2, at + 0x1C);
}
static void check(const LensFlareAndCoronaExtraData& d, const char* bytes, const char* thing) {
    SAME(d, float0, LENS);
    SAME(d, zoffset, LENS + 0xC);
    SAME(d, packedVector, LENS + 0x10);
    SAME(d, modelMode, LENS + 0x24);
    SAME(d, mode, LENS + 0x60);
    SAME(d, packedVectors, LENS + 0x80);
    SAME(d, plainVectors, LENS + 0xA0);
    CHECK(!d.texture[0] && (const char*)d.texture[1] == thing && (const char*)d.texture[3] == thing && (const char*)d.material == thing);
    SAME(d, gapF4, LENS + 0xF4);
    SAME(d, fadeAlphaOnly, LENS + 0x124);
    SAME(d, fade, LENS + 0x134);
    SAME(d, float154, LENS + 0x154);
    SAME(d, offset, LENS + 0x160);
    CHECK(d.numBillboards == 2);
    check(d.billboards[0], bytes, LENSBOARDS, thing);
    check(d.billboards[1], bytes, LENSBOARDS + 0x48, nullptr);
}
static void check(const DeferredRenderingExtraData& d, const char* bytes, const char* thing) {
    SAME(d, packedVectors, DEFERRED + 4);
    SAME(d, plainVectors, DEFERRED + 0x24);
    CHECK(!d.texture[0] && (const char*)d.texture[1] == thing && (const char*)d.texture[3] == thing && (const char*)d.material == thing);
    SAME(d, scale, DEFERRED + 0x78);
    SAME(d, angle88, DEFERRED + 0x88);
    SAME(d, fade, DEFERRED + 0x8C);
    SAME(d, instanceParamFromMatrixB7, DEFERRED + 0xB7);
    SAME(d, params, DEFERRED + 0xB8);
    SAME(d, byteD8, DEFERRED + 0xD8);
    SAME(d, lightRatherThanCorona, DEFERRED + 0xE0);
    SAME(d, scaleModeE1, DEFERRED + 0xE1);
    SAME(d, byteE3, DEFERRED + 0xE3);
    SAME(d, animations, DEFERRED + 0xE4);
    CHECK(d.numBillboards == 1);
    check(d.billboards[0], bytes, DEFERREDBOARDS, thing);
}

static int malformed;
static void run(const Part& p, uint32_t family, bool valid, const std::function<void(Extra&, const char*, const char*)>& expect = {}) {
    GenericSection generic;
    ResolveSection* handlers[16] = {&generic};
    auto file = build({p, Part{0, THING, std::vector<char>(4)}});
    drm::Plan plan;
    CHECK(drm::decode(file.data(), file.size(), plan));
    SectionRecord record;
    CHECK(record.load<storage>(plan, file.data(), handlers, 1, [](uint32_t, ResolveSection&, uint32_t) {}));
    const auto* bytes = static_cast<const char*>(record.get(0)->base());
    const auto address = reinterpret_cast<uintptr_t>(bytes);
    auto extra = convertIntroExtraData(record, address + (family == Extra::Deferred ? DEFERRED : LENS), family);
    if (family == Extra::Deferred) { // the same thing as the light of an effect
        const auto light = convertDtp(record, address + DEFERRED, static_cast<EffectLight*>(nullptr));
        CHECK(!!light == valid);
        if (light && extra) {
            const auto& d = *static_cast<const EffectLight*>(light.get());
            const auto word = [&](uint32_t at) { return drm::word(bytes + DEFERRED + at); };
            CHECK(d.shape == uint16_t(word(0x11C)) && d.weaponMarker == word(0x120) && d.placeKind == word(0x124) && d.place == word(0x128));
            CHECK(d.material == extra->deferred.material && d.numBillboards == extra->deferred.numBillboards && !d.billboards == !extra->deferred.billboards);
            CHECK(!std::memcmp(d.params, extra->deferred.params, sizeof(d.params)) && !std::memcmp(d.scale, extra->deferred.scale, sizeof(d.scale)));
        }
    }
    CHECK(!!extra == valid && (!native || !std::memcmp(bytes, p.bytes.data(), SIZE)));
    if (extra && expect) expect(*extra, bytes, static_cast<const char*>(record.get(1)->base()));
    CHECK(!convertIntroExtraData(record, 0, Extra::LensFlare) && !convertIntroExtraData(record, address + SIZE - 0x40, Extra::Deferred));
    malformed += !valid;
}

int main() {
    for (int i = 0; i < 2; ++i) {
        run(fixture(), Extra::LensFlare, true, [](Extra& e, const char* bytes, const char* thing) {
            CHECK(e.data() == &e.lensFlare);
            check(e.lensFlare, bytes, thing);
            if (!native) check(*reinterpret_cast<const LensFlareAndCoronaExtraData*>(bytes + LENS), bytes, thing);
        });
        run(fixture(), Extra::Deferred, true, [](Extra& e, const char* bytes, const char* thing) {
            CHECK(e.data() == &e.deferred);
            check(e.deferred, bytes, thing);
            if (!native) check(*reinterpret_cast<const DeferredRenderingExtraData*>(bytes + DEFERRED), bytes, thing);
        });
    }
    for (bool valid : {true, false}) { // zeros, once complete and once a word short
        GenericSection generic;
        ResolveSection* handlers[16] = {&generic};
        auto file = build({Part{0, 1, std::vector<char>(0x16C - (valid ? 0 : 4))}, Part{0, 2, std::vector<char>(0x11C - (valid ? 0 : 4))}});
        drm::Plan plan;
        CHECK(drm::decode(file.data(), file.size(), plan));
        SectionRecord record;
        CHECK(record.load<storage>(plan, file.data(), handlers, 1, [](uint32_t, ResolveSection&, uint32_t) {}));
        const uint32_t families[] = {Extra::LensFlare, Extra::Deferred};
        for (uint32_t i = 0; i < 2; ++i)
            CHECK(!!convertIntroExtraData(record, reinterpret_cast<uintptr_t>(record.get(i)->base()), families[i]) == valid);
    }
    for (uint32_t count : {2u, 0u, 3u, UINT32_MAX}) { // a body
        Part body{0, 9, std::vector<char>(0x10 + 2 * 0x24)};
        body.put(0, 7), body.put(4, count), body.local(8, 0x10);
        for (uint32_t at = 0x10; at < body.bytes.size(); at += 4) body.put(at, 0x100 + at);
        GenericSection generic;
        ResolveSection* handlers[16] = {&generic};
        auto file = build({body});
        drm::Plan plan;
        CHECK(drm::decode(file.data(), file.size(), plan));
        SectionRecord record;
        CHECK(record.load<storage>(plan, file.data(), handlers, 1, [](uint32_t, ResolveSection&, uint32_t) {}));
        auto converted = convertIntroExtraData(record, reinterpret_cast<uintptr_t>(record.get(0)->base()), Extra::DeadBody);
        CHECK(!!converted == (count <= 2));
        if (converted) {
            const auto& d = *static_cast<dtp::IntroDataDeadBody*>(converted->data());
            CHECK(d.type == 7 && d.numItems == count && converted->bodyItems.size() == count);
            CHECK(!count || (d.items[0].pickupDtpIndex == 0x110 && d.items[1].pickupDtpIndex == 0x134 && d.items[1].dword20 == 0x154));
        }
    }
    for (uint32_t size : {0x58, 0x54, 0x30, 0x2C, 0x28}) { // the damage is only there as a whole
        const bool valid = size >= 0x2C, harms = size == 0x58;
        Part trigger{0, 9, std::vector<char>(size)};
        trigger.put(0, 0x10), trigger.bytes[0x18] = 1;
        for (uint32_t at = 0x1C; at < trigger.bytes.size(); at += 4) trigger.put(at, 0x3C010000 | at);
        GenericSection generic;
        ResolveSection* handlers[16] = {&generic};
        auto file = build({trigger});
        drm::Plan plan;
        CHECK(drm::decode(file.data(), file.size(), plan));
        SectionRecord record;
        CHECK(record.load<storage>(plan, file.data(), handlers, 1, [](uint32_t, ResolveSection&, uint32_t) {}));
        auto converted = convertIntroExtraData(record, reinterpret_cast<uintptr_t>(record.get(0)->base()), Extra::TriggerVolume);
        CHECK(!!converted == valid);
        if (converted) {
            const auto& d = *static_cast<TriggerVolumeExtraData*>(converted->data());
            const char* bytes = trigger.bytes.data();
            CHECK(d.shape == TriggerVolumeExtraData::BOX);
            SAME(d, halfSize, 0x1C);
            SAME(d, radius, 0x28);
            if (size >= 0x30) CHECK(d.oneSided == 0x2C);
            if (harms) SAME(d, playerDamage, 0x44);
            if (harms) SAME(d, damageType, 0x50);
            if (!harms && sizeof(void*) == 8) CHECK(!d.playerDamage && !d.peopleDamage && !d.damageType);
        }
    }
    run(fixture(), 4, false); // no conversion for this family

    for (bool valid : {true, false}) {
        Part uber{0, 7, std::vector<char>(0x174)};
        uber.put(0, 0x11);
        uber.local(0x68, 0x134);
        uber.bytes[0xD8] = 2;
        uber.bytes[0x2C] = 1, uber.local(0x30, 0x14C), uber.put(0x14C, 71), uber.put(0x150, 73);
        uber.bytes[0xDC] = 1, uber.local(0x78, 0x154);
        uber.put(0x154, 2), uber.put(0x158, 1), uber.put(0x160, 0x41000000), uber.bytes[0x164] = 1, uber.put(0x170, 0x40000000);
        uber.bytes[0x24] = 2, uber.local(0x18, 0x14C);
        uber.bytes[0x25] = 1, uber.local(0x1C, 0x138), uber.local(0x13C, 0x14C); // in the first link
        uber.put(0x140, 3), uber.put(0x144, 0xABCD), uber.put(0x148, 4);
        uber.bytes[0x38] = 1;
        uber.put(0x44, 1);
        uber.local(0x48, 0xE4);
        uber.bytes[0x57] = 5, uber.bytes[0x58] = 1, uber.bytes[0x59] = 6;
        uber.put(0x5C, 41);
        uber.put(0x60, 17);
        uber.byId(0x64, 0, 0x7CE4); // a pointer, not an id
        uber.local(0x6C, 0xE8);
        uber.local(0x88, 0xF4);
        uber.put(0x90, 7), uber.bytes[0xC4] = 1;
        uber.bytes[0xD9] = 1;
        uber.bytes[0xE0] = 1;
        uber.put(0xE4, 53);
        uber.put(0xE8, 2);
        uber.put(0xEC, valid ? 1 : 9);
        uber.local(0xF0, 0xFC);
        uber.put(0xF4, 59);
        uber.put(0xFC, 61);
        GenericSection generic;
        ResolveSection* handlers[16] = {&generic};
        Part paper{0, 0x7CE4, std::vector<char>(0x60)};
        paper.put(0, 81);
        paper.local(4, 0x1C), paper.put(8, 1), paper.put(0x1C, 82 | 83 << 16);
        paper.local(0xC, 0x38), paper.put(0x10, 1), paper.put(0x38, 84 | 85 << 16);
        auto file = build({uber, paper});
        drm::Plan plan;
        CHECK(drm::decode(file.data(), file.size(), plan));
        SectionRecord record;
        CHECK(record.load<storage>(plan, file.data(), handlers, 1, [](uint32_t, ResolveSection&, uint32_t) {}));
        const auto address = reinterpret_cast<uintptr_t>(record.get(0)->base());
        auto converted = convertIntroExtraData(record, address, Extra::UberObject);
        CHECK(!!converted == valid);
        if (converted) {
            const auto& d = converted->uber;
            CHECK(d.numEMail == 1 && d.email[0] == 53 && d.keycode == 41 && d.byte58 == 1 && d.canBeHacked == 1);
            CHECK(d.ireader == 17);
            CHECK(d.soundRoom == 7 && d.cannotBeDamaged == 1);
            CHECK(d.numSettings == 1 && *d.settings[0].value == 71);
            CHECK(d.numDefaultPrograms == 1 && d.defaultPrograms[0] == 59);
            CHECK(d.newspaper && d.newspaper->stridx_name == 81 && d.newspaper->mainArticles[0].stridx_text == 83 && d.newspaper->secondaryArticles[0].stridx_headline == 84);
            CHECK(d.HasLinks() && d.numLinks == 2 && d.links[1].output == 3 && d.links[1].target == 0xABCD && d.links[1].event == 4);
            CHECK(d.numStartEvents == 2 && d.startEvents[0] == 71 && d.startEvents[1] == 73);
            CHECK(d.linkedElevator == d.IsElevator && d.elevatorIds[0] == 71 && d.elevatorIds[1] == 73);
            CHECK(d.numMotions == 1 && d.motions[0].section == 2 && d.motions[0].motion == 1 && d.motions[0].to == 8.f &&
                d.motions[0].hasSpeed == 1 && !d.motions[0].hasAcceleration && d.motions[0].acceleration == 2.f);
            CHECK(d.numLoot == 1 && d.loot[0].sectionIndex == 2 && d.loot[0].items[0].pickupDtpIndex == 61);
        }
    }

    { // what a new player has
        auto convert = [&](bool valid, const std::function<void(Part&)>& change = {}, const std::function<void(const dtp::IntroDataPlayer&)>& expect = {}) {
            constexpr uint32_t ITEMS = 0x44, AUGMENTATIONS = ITEMS + 2 * 0x2C, INDICES = AUGMENTATIONS + 2 * 0xC;
            Part p{0, 8, std::vector<char>(INDICES + 2 * 4)};
            p.put(0, 0x40B), p.put(4, 1), p.put(8, 0xFFFFFFFF), p.put(0x10, 2), p.put(0x18, 9), p.put(0x2C, 3), p.put(0x3C, 2);
            p.local(0x14, ITEMS), p.local(0x40, AUGMENTATIONS);
            p.put(ITEMS, 0x5FB), p.put(ITEMS + 0xC, 1), p.bytes[ITEMS + 0x10] = 1, p.put(ITEMS + 0x28, 10);
            p.put(ITEMS + 0x2C, 0x5FC), p.put(ITEMS + 0x2C + 0xC, 20);
            p.put(AUGMENTATIONS, 4), p.put(AUGMENTATIONS + 4, 2), p.local(AUGMENTATIONS + 8, INDICES);
            p.put(AUGMENTATIONS + 0xC, 6); // without upgrades
            p.put(INDICES, 2), p.put(INDICES + 4, 1);
            if (change) change(p);
            GenericSection generic;
            ResolveSection* handlers[16] = {&generic};
            auto file = build({p});
            drm::Plan plan;
            CHECK(drm::decode(file.data(), file.size(), plan));
            SectionRecord record;
            CHECK(record.load<storage>(plan, file.data(), handlers, 1, [](uint32_t, ResolveSection&, uint32_t) {}));
            const auto address = reinterpret_cast<uintptr_t>(record.get(0)->base());
            auto converted = convertIntroExtraData(record, address, Extra::Player);
            CHECK(!!converted == valid);
            if (converted && expect) expect(*static_cast<dtp::IntroDataPlayer*>(converted->data()));
#ifndef ICARUS_NATIVE_RESOURCES
            if (converted && expect) expect(*reinterpret_cast<dtp::IntroDataPlayer*>(address)); // used in place
#endif
        };
        convert(true, {}, [](const dtp::IntroDataPlayer& d) {
            CHECK(d.primaryWeapon == 1 && d.secondaryWeapon == 0xFFFFFFFF && d.flags == 9 && d.playerModel == 3);
            CHECK(d.numItems == 2 && d.items[0].pickup == 0x5FB && d.items[0].count == 1 && d.items[0].isCustom && d.items[0].loaded == 10);
            CHECK(d.items[1].pickup == 0x5FC && d.items[1].count == 20 && !d.items[1].isCustom);
            CHECK(d.numAugmentations == 2 && d.augmentations[0].index == 4 && d.augmentations[0].numUpgrades == 2);
            CHECK(d.augmentations[0].upgrades[0] == 2 && d.augmentations[0].upgrades[1] == 1);
            CHECK(d.augmentations[1].index == 6 && !d.augmentations[1].numUpgrades);
        });
        convert(true, [](Part& p) { p.put(0x10, 0), p.put(0x3C, 0); }, [](const dtp::IntroDataPlayer& d) { CHECK(!d.numItems && !d.numAugmentations); });
        convert(false, [](Part& p) { p.put(0, 0x40C); }); // another kind of data
        for (uint32_t site : {0x10u, 0x3Cu, 0x44u + 2 * 0x2C + 4}) for (uint32_t count : {50u, 0x40000000u, UINT32_MAX})
            convert(false, [&](Part& p) { p.put(site, count); });
        convert(false, [](Part& p) { p.put(0x44 + 2 * 0x2C + 0xC + 4, 1); }); // upgrades that are not there
        convert(false, [](Part& p) { p.bytes.resize(0x40), p.fixups[0].clear(); });
    }

    struct { uint32_t family, count, billboards, first; std::vector<uint32_t> objects; } cases[] = {
        {Extra::LensFlare, LENS + 4, LENS + 8, LENSBOARDS, {LENS + 0xE0, LENS + 0xEC, LENS + 0xF0, LENSBOARDS, LENSBOARDS + 0x48}},
        {Extra::Deferred, DEFERRED + 0x114, DEFERRED + 0x118, DEFERREDBOARDS, {DEFERRED + 0x64, DEFERRED + 0x70, DEFERRED + 0xDC, DEFERREDBOARDS}}};
    for (const auto& c : cases) {
        auto edit = [&](bool valid, const std::function<void(Part&)>& change, const std::function<void(Extra&, const char*, const char*)>& expect = {}) {
            Part p = fixture();
            change(p);
            run(p, c.family, valid, expect);
        };
        auto link = [&](Part& p, uint32_t target) {
            auto& f = p.fixups[0];
            for (size_t i = 0; i < f.size(); i += 2) if (f[i] == c.billboards) f[i + 1] = target;
        };
        auto unlink = [&](Part& p, uint32_t value) {
            auto& f = p.fixups[0];
            for (size_t i = 0; i < f.size(); i += 2) if (f[i] == c.billboards) { f.erase(f.begin() + i, f.begin() + i + 2); break; }
            p.put(c.billboards, value);
        };
        edit(true, [&](Part& p) { p.put(c.count, 0), unlink(p, 0); }, [](Extra& e, const char*, const char*) {
            CHECK(e.family == Extra::LensFlare ? !e.lensFlare.billboards : !e.deferred.billboards);
        });
        edit(false, [&](Part& p) { p.put(c.count, 0), unlink(p, c.first); }); // stray, even if it is empty
        edit(false, [&](Part& p) { unlink(p, 0); });
        edit(false, [&](Part& p) { unlink(p, c.first); });
        edit(false, [&](Part& p) { link(p, SIZE - 0x44); });
        edit(false, [&](Part& p) { link(p, LENS + 2); });
        for (uint32_t count : {4u, 0x40000000u, UINT32_MAX}) edit(false, [&](Part& p) { p.put(c.count, count); });
        for (uint32_t site : c.objects)
            edit(false, [&](Part& p) { // an id that nothing resolves
                auto& f = p.fixups[4];
                for (size_t i = 0; i < f.size(); ++i) if ((f[i] & 0x1FFFFFF) == site / 4) { f.erase(f.begin() + i); p.put(site, 5); return; }
                CHECK(false);
            });
    }
    for (int kind = 0; kind < 6; ++kind) { // the voice of a person
        Part npc{0, 7, std::vector<char>(0x80)};
        npc.put(0, kind == 4 ? 0x400 : 0x409), npc.put(0x48, 0xFFFF0007), npc.put(0x78, 1), npc.put(0x7C, 76), npc.put(0x5C, 6), npc.put(0x60, 0x41F00000);
        if (kind == 4) npc.bytes.resize(8); // data of another kind
        else if (kind == 5) npc.bytes.resize(0x74); // too short
        else if (kind == 1) npc.local(0x3C, 0x78);
        else if (kind == 2) npc.local(0x3C, 0x7C);
        else if (kind == 3) npc.local(0x3C, 0x7A);
        const bool valid = kind != 2 && kind != 3 && kind != 5;
        GenericSection generic;
        ResolveSection* handlers[16] = {&generic};
        auto file = build({npc});
        drm::Plan plan;
        CHECK(drm::decode(file.data(), file.size(), plan));
        SectionRecord record;
        CHECK(record.load<storage>(plan, file.data(), handlers, 1, [](uint32_t, ResolveSection&, uint32_t) {}));
        auto converted = convertIntroExtraData(record, reinterpret_cast<uintptr_t>(record.get(0)->base()), Extra::Npc);
        CHECK(!!converted == valid);
        malformed += !valid;
        if (!converted) continue;
        CHECK(converted->data() == &converted->npc && converted->npc.type == (kind == 4 ? 0x400 : 0x409) && converted->npc.ownVoice == (kind == 4 ? 0xFFFF : 7));
        if (kind != 4) CHECK(converted->npc.flags == 6 && converted->npc.health == 30);
        CHECK(kind == 1 ? converted->npc.voice->kind == 1 && converted->npc.voice->number == 76 : !converted->npc.voice);
    }
    enum { INTRO = 0, LIST = 0x84, HERE = 0x94, ENTRIES = 0xA4, END = 0x114 };
    auto person = [&](bool valid, const std::function<void(Part&)>& change, const std::function<void(const dtp::IntroDataNpc&)>& expect = {}) {
        Part npc{0, 7, std::vector<char>(END)}; // with two occupations
        npc.put(0, 0x409), npc.put(0x48, 0xFFFF), npc.put(0x54, 1), npc.put(0x60, 0x41F00000), npc.put(0x18, 4);
        npc.local(0x58, LIST), npc.local(LIST + 4, HERE), npc.local(HERE + 0xC, ENTRIES);
        npc.put(HERE, 100), npc.put(HERE + 8, 2);
        npc.put(ENTRIES, 0x7CD5), npc.put(ENTRIES + 4, 30), npc.put(ENTRIES + 8, 0x41200000), npc.put(ENTRIES + 0x18, 0xFFFFFFFF);
        npc.put(ENTRIES + 0x38, 0x365), npc.put(ENTRIES + 0x3C, 70);
        change(npc);
        GenericSection generic;
        ResolveSection* handlers[16] = {&generic};
        auto file = build({npc});
        drm::Plan plan;
        CHECK(drm::decode(file.data(), file.size(), plan));
        SectionRecord record;
        CHECK(record.load<storage>(plan, file.data(), handlers, 1, [](uint32_t, ResolveSection&, uint32_t) {}));
        auto converted = convertIntroExtraData(record, reinterpret_cast<uintptr_t>(record.get(0)->base()), Extra::Npc);
        CHECK(!!converted == valid);
        malformed += !valid;
        if (converted && expect) expect(converted->npc);
    };
    auto unlink = [](Part& p, uint32_t site) {
        auto& f = p.fixups[0];
        for (size_t i = 0; i < f.size(); i += 2) if (f[i] == site) { p.put(site, f[i + 1]); f.erase(f.begin() + i, f.begin() + i + 2); return; }
    };
    auto move = [&](Part& p, uint32_t site, uint32_t to) { unlink(p, site), p.local(site, to); };
    person(true, [](Part&) {}, [](const dtp::IntroDataNpc& npc) {
        CHECK(npc.start == dtp::IntroDataNpc::Occupied && npc.health == 30 && npc.faction == 4 && !npc.settings && npc.behaviour->kind == dtp::NpcBehaviour::Here);
        const auto& here = *npc.behaviour->here;
        CHECK(here.count == 2 && here.percent == 100 && here.entries[0].graph == 0x7CD5 && here.entries[0].weight == 30 && here.entries[0].min == 10);
        CHECK(here.entries[0].unknown10[2] == UINT32_MAX && here.entries[1].graph == 0x365 && here.entries[1].weight == 70);
    });
    person(true, [&](Part& p) { p.put(0x54, 2); }, [](const dtp::IntroDataNpc& npc) { CHECK(!npc.behaviour && !npc.route); });
    person(true, [&](Part& p) { unlink(p, 0x58), p.put(0x58, 0); }, [](const dtp::IntroDataNpc& npc) { CHECK(!npc.behaviour); });
    person(false, [&](Part& p) { unlink(p, 0x58); });
    auto route = [&](Part& p) { p.put(0x54, 0), unlink(p, LIST + 4), p.local(LIST, ENTRIES), p.put(LIST + 4, 0xFFFFFFFF); }; // a way, which only the level knows
    person(true, route, [](const dtp::IntroDataNpc& npc) { CHECK(npc.start == dtp::IntroDataNpc::Walks && npc.route->node == -1 && !npc.route->set); });
    person(false, [&](Part& p) { route(p), move(p, 0x58, END - 4); });
    auto anchor = [&](Part& p) { // the list comes after the id of the anchor and the section
        const uint32_t at = uint32_t(p.bytes.size());
        p.bytes.resize(at + 0x18);
        p.put(LIST, 1), move(p, LIST + 4, at), p.put(at, 0x50B8), p.put(at + 4, 3), p.put(at + 8, 100), p.put(at + 0x10, 2), p.local(at + 0x14, ENTRIES);
        return at;
    };
    person(true, [&](Part& p) { anchor(p); }, [](const dtp::IntroDataNpc& npc) {
        CHECK(npc.behaviour->kind == dtp::NpcBehaviour::AtAnchor);
        const auto& at = *npc.behaviour->atAnchor;
        CHECK(at.anchor == 0x50B8 && at.section == 3 && at.list.count == 2 && at.list.percent == 100 && at.list.entries[1].graph == 0x365);
    });
    person(false, [&](Part& p) { const uint32_t at = anchor(p); p.put(at + 0x10, 3); });
    person(false, [&](Part& p) { const uint32_t at = anchor(p); unlink(p, at + 0x14); });
    person(false, [&](Part& p) { anchor(p), move(p, LIST + 4, uint32_t(p.bytes.size()) - 0x10); });
    person(true, [&](Part& p) { p.put(LIST, 2); }, [](const dtp::IntroDataNpc& npc) { CHECK(npc.behaviour->kind == 2 && !npc.behaviour->here); });
    person(true, [&](Part& p) { p.put(HERE + 8, 0); }, [](const dtp::IntroDataNpc& npc) { CHECK(!npc.behaviour->here->count); });
    for (uint32_t count : {3u, 0x10000001u, UINT32_MAX}) person(false, [&](Part& p) { p.put(HERE + 8, count); });
    auto items = [&](Part& p) { // what they carry, and which of it is in their hands
        const uint32_t at = uint32_t(p.bytes.size());
        p.bytes.resize(at + 2 * 0x2C);
        p.put(0x64, 1), p.put(0x68, UINT32_MAX), p.put(0x70, 2), p.local(0x74, at);
        p.put(at, 1532), p.put(at + 0xC, 1000), p.put(at + 0x2C, 1531), p.put(at + 0x2C + 0xC, 1);
    };
    person(true, items, [](const dtp::IntroDataNpc& npc) {
        CHECK(npc.weapon == 1 && npc.grenade == -1 && npc.numItems == 2 && npc.items[0].pickup == 1532 && npc.items[0].count == 1000 && npc.items[1].pickup == 1531);
    });
    for (uint32_t count : {3u, 0x8000000u, UINT32_MAX}) person(false, [&](Part& p) { items(p), p.put(0x70, count); });
    person(false, [&](Part& p) { items(p), unlink(p, 0x74); });
    for (uint32_t count : {3u, 0x8000000u, UINT32_MAX}) person(false, [&](Part& p) { p.put(HERE + 8, count); });
    person(false, [&](Part& p) { move(p, 0x58, END - 8); });
    person(false, [&](Part& p) { move(p, LIST + 4, END - 8); });
    person(false, [&](Part& p) { move(p, HERE + 0xC, ENTRIES + 4); });
    person(false, [&](Part& p) { move(p, HERE + 0xC, ENTRIES + 2); });
    for (uint32_t site : {0x58u, LIST + 4u, HERE + 0xCu}) person(false, [&](Part& p) { unlink(p, site); });
    std::printf("%zu-bit intro data conversion passed, %d malformed\n", sizeof(void*) * 8, malformed);
}
