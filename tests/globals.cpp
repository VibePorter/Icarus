#include "render.h"
#include "cdcFile/FileHelpers.h"
#include "cdcFile/HackFileSystem.h"
#include "cdcGameShell/cdcGameShell.h"
#include "cdcObjects/ObjectManager.h"
#include "cdcResource/DTPDataSection.h"
#include "cdcResource/ObjectSection.h"
#include "cdcResource/Resolve.h"
#include "cdcResource/ResolveObject.h"
#include "cdcWorld/Object.h"
#include "game/Actor/AugmentationSystem.h"
#include "game/Gameloop.h"
#include "game/GlobalData.h"
#include "game/ui/Scaleform/ScaleformManager.h"
#include <functional>
#include <string>
#include <windows.h>
#undef FindResource

char pathPrefix[36]{}, buildType[16]{};
GlobalDatabase* globalDatabase; // the engine's users read these
GlobalPlayerInfo* globalPlayerInfo;
const char* localstr_get(uint32_t id) { return id == 0xD1 ? "found" : ""; }

namespace cdc {
static HackFileSystem disk;
static GenericSection generic;
static DTPDataSection dtpHandler;
static ObjectSection objectHandler;
ResolveSection* g_resolveSections[16] = {&generic, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, &dtpHandler,
                                         nullptr, nullptr, nullptr, &objectHandler};
FileSystem* getDefaultFileSystem() { return &disk; }
void GameShell::LOAD_ObjectFileName(char* name, const char* object) { std::sprintf(name, "%s%s.drm", pathPrefix, object); }
int32_t Resolve::Release(ResolveObject*& object) {
    if (object && object->Release() == 0) object = nullptr;
    return 0;
}
char* FSHelper_ReadFile(const char*) {
    auto* bytes = new char[64]{};
    std::strcpy(bytes, "3\r\n1,database\r\n2,player\r\n3,loading\r\n");
    return bytes;
}
}

constexpr uint32_t DATABASE = 5, PLAYER = 6, LOADING = 7, EFFECTS = 0x5A0, THING = 61, OTHERTHING = 62;
constexpr uint32_t GOALS = 0x5B0, STRINGS = 0x6A0, BARKS = 0x6B0, DBTEXT = 0x6C0, RULES = 0x6E0, TUNINGS = 0x728, FACTS = 0x778, FACTVALUES = 0x7A8, FACTIONS = 0x7B4, RELATIONS = 0x7E4, DBBYTES = 0x7F4;
constexpr uint32_t UPGRADES = 0xE50, VALUES = 0xE70, MODELS = 0xE80, AUGMENTATIONS = 0xE88, OVERRIDES = 0xE90, EFFECTSOFPLAYER = 0xEA8, PLBYTES = 0xEC0;
constexpr uint32_t SETS = 0x1D0, LOTEXT = 0x280, LOMARKS = 0x290, LOBYTES = 0x298;
constexpr uint32_t VARS = 0x20, PASSES = 0x50, PREPASSES = 0x190, TEXTURES = 0x2D0, FXTEXT = 0x308, FXBYTES = 0x320;
constexpr uint32_t setSites[] = {0x148, 0x154, 0x170, 0x174, 0x17C, 0x184, 0x18C, 0x194, 0x19C, 0x1A0, 0x1C0};

// Words without a meaning have a value that tells where they are.
static Part filled(uint32_t id, uint32_t size) {
    Part p{7, id, std::vector<char>(size)};
    for (uint32_t at = 0; at < size; at += 4) p.put(at, 0xA0000000 | at);
    return p;
}
static Part thing(uint32_t id = THING) { return {0, id, std::vector<char>(16)}; } // each file has its own copy
static void text(Part& p, uint32_t at, const char* s) { std::memcpy(p.bytes.data() + at, s, std::strlen(s) + 1); }

static std::vector<Part> database() {
    Part p = filled(DATABASE, DBBYTES);
    p.local(0x18, DBTEXT); // unknown, but a pointer
    p.put(0x1C, OTHERTHING);
    p.fixups[2].push_back(0x1C / 4 | 0 << 25); // a handle
    p.put(0x10, 2);
    p.local(0x14, FACTIONS);
    p.local(FACTIONS, DBTEXT + 4);
    p.put(FACTIONS + 8, 4);
    p.put(FACTIONS + 0x10, 2);
    p.local(FACTIONS + 0x14, RELATIONS);
    p.put(FACTIONS + 0x18, 0), p.put(FACTIONS + 0x28, 0), p.put(FACTIONS + 0x2C, 0); // no name and no relations
    p.put(0x08, 2);
    p.local(0x0C, GOALS);
    p.local(0x8C, STRINGS);
    p.put(0x90, 2);
    p.local(0x1D0, DBTEXT);
    p.put(0x1DC, 3);
    p.put(0x6C, 2);
    p.local(0x70, RULES);
    p.put(0x274, 2);
    p.local(0x278, TUNINGS);
    p.put(0x49C, 2);
    p.local(0x4A0, TUNINGS + 8);
    p.local(RULES, DBTEXT + 18);
    p.put(RULES + 0x24, 0); // without a name
    p.local(0x1E0, BARKS);
    p.put(0x20, 2);
    p.local(0x24, FACTS);
    p.local(FACTS, DBTEXT + 18);
    p.put(FACTS + 0x10, 3);
    p.local(FACTS + 0x14, FACTVALUES);
    p.put(FACTS + 0x18, 0); // no name and no values
    p.put(FACTS + 0x28, 0);
    p.put(FACTS + 0x2C, 0);
    p.local(GOALS, DBTEXT + 4);
    p.put(GOALS + 0x78, 0); // without a name
    p.local(STRINGS, DBTEXT + 9);
    p.put(STRINGS + 4, 0xD1);
    p.local(STRINGS + 8, DBTEXT + 13);
    p.put(STRINGS + 12, 0xD2);
    p.local(BARKS, DBTEXT + 18);
    p.put(BARKS + 4, 0);
    p.local(BARKS + 8, DBTEXT + 4);
    text(p, DBTEXT, "map"), text(p, DBTEXT + 4, "goal"), text(p, DBTEXT + 9, "$ok"), text(p, DBTEXT + 13, "$two"), text(p, DBTEXT + 18, "bark");
    const uint32_t params = 0x4C4;
    p.put(params, 0xFF);
    p.put(params + 4, 0x3F800000);  // 1
    p.put(params + 0x40 + 0x70, 0x40A00000); // 5, first member of the last plain vector
    for (uint32_t i = 0; i < 11; ++i) p.put(params + 0xC0 + i * 4, i == 1 ? 1 : i == 10 ? 16 : 0);
    return {p, thing(OTHERTHING)};
}
static std::vector<Part> player() {
    Part p = filled(PLAYER, PLBYTES);
    p.local(0x00, UPGRADES);
    p.local(0x08, VALUES); // unknown, but a pointer
    p.put(0xE48, 3);
    p.local(0xE4C, MODELS + 2); // aligned to two bytes only
    p.put(UPGRADES, 2);
    p.local(UPGRADES + 4, AUGMENTATIONS);
    p.put(UPGRADES + 8, 2);
    p.local(UPGRADES + 12, VALUES);
    p.put(UPGRADES + 0x10, 3);
    p.local(UPGRADES + 0x14, OVERRIDES);
    p.put(UPGRADES + 0x18, 2);
    p.local(UPGRADES + 0x1C, EFFECTSOFPLAYER);
    p.put(OVERRIDES, kEnergyRechargeRate), p.put(OVERRIDES + 4, 0);
    p.put(OVERRIDES + 8, kMarksNumber), p.put(OVERRIDES + 12, 5);
    p.put(OVERRIDES + 16, 1000), p.put(OVERRIDES + 20, 0); // there is no such upgrade
    p.put(EFFECTSOFPLAYER, 1), p.put(EFFECTSOFPLAYER + 4, 0x3F800000), p.put(EFFECTSOFPLAYER + 8, 0x101);
    p.put(EFFECTSOFPLAYER + 12, 5), p.put(EFFECTSOFPLAYER + 16, 0xBF800000), p.put(EFFECTSOFPLAYER + 20, 0);
    p.put(0xAD0, 51), p.put(0xAD4, 52);
    p.put(VALUES, kWirelessInteractionMaxRange);
    p.put(VALUES + 4, 0x40400000); // 3
    p.put(VALUES + 8, kMarksNumber);
    p.put(VALUES + 12, 77);
    p.put(MODELS, 11 << 16);
    p.put(MODELS + 4, 13 << 16 | 12);
    return {p, thing(OTHERTHING + 1)};
}
static std::vector<Part> loading() {
    Part p = filled(LOADING, LOBYTES);
    p.put(0x08, 2), p.local(0x0C, LOMARKS);
    p.byId(LOMARKS, 0, THING);
    p.put(LOMARKS + 4, 0);
    p.local(0x10, LOTEXT); // unknown, but a pointer
    p.cross(0x144, 1, 4);  // unknown layout
    for (uint32_t i = 0; i < 11; ++i) // the first and the third share a set, the last has none
        if (i < 10) p.local(setSites[i], SETS + (i % 2) * 0x58);
        else p.put(setSites[i], 0);
    for (uint32_t set : {SETS, SETS + 0x58}) {
        for (uint32_t at = 0; at < 0x58; at += 4) p.put(set + at, 0);
        p.local(set, set == SETS ? LOTEXT : LOTEXT + 5);
        p.put(set + 0x10, 1);
        p.local(set + 0x14, set + 0x50);
        p.put(set + 0x50, 9);
    }
    text(p, LOTEXT, "even"), text(p, LOTEXT + 5, "odd");
    return {p, thing()};
}
static std::vector<Part> effects() {
    Part p = filled(EFFECTS, FXBYTES);
    p.put(0x00, 2), p.local(0x04, VARS);
    p.put(0x08, 2), p.local(0x0C, PASSES);
    p.put(0x10, 2), p.local(0x14, TEXTURES);
    for (uint32_t i = 0; i < 2; ++i) {
        p.local(VARS + i * 0x18, FXTEXT + i * 4);
        p.local(PASSES + i * 0xA0, FXTEXT + i * 4);
        p.local(PREPASSES + i * 0xA0, FXTEXT + 4 - i * 4);
        p.local(TEXTURES + i * 0x1C, FXTEXT + i * 4);
    }
    p.put(PASSES + 4, 2);
    p.local(PASSES + 8, PREPASSES);
    p.put(PASSES + 0xA4, 0);
    p.put(PASSES + 0xA8, 0);
    p.byId(PASSES + 0x94, 0, THING);
    p.byId(PASSES + 0xA0 + 0x94, 0, 999); // absent material
    p.byId(PREPASSES + 0x98, 0, THING);
    p.put(PREPASSES + 0xA0 + 0x98, 0);
    text(p, FXTEXT, "one"), text(p, FXTEXT + 4, "two");
    return {p, thing()};
}

// Expectations for the payload used in place and for the converted data
#define SAME(object, member, at) CHECK(!std::memcmp(&(object).member, source.data() + (at), sizeof((object).member)))
static bool is(const void* a, const void* b) { return a == b; }
static bool same(const char* a, const char* b) { return a && !std::strcmp(a, b); }

static void check(GlobalDatabase& d, const char*, const char*, bool converted) {
    const auto source = database()[0].bytes;
    SAME(d, pad0, 0);
    SAME(d, pad4, 4);
    if (converted) CHECK(!drm::word(d.pad18)); // a pointer without a type
    CHECK(drm::word(d.pad18 + 4) == generic.FindResource(OTHERTHING));
    CHECK(d.numFactions == 2 && same(d.factions[0].name, "goal") && d.factions[0].attitude == Faction::HostileToPlayer && d.factions[0].numRelations == 2);
    SAME(d, factions[0].relations[1], RELATIONS + 8);
    CHECK(!d.factions[1].name && !d.factions[1].numRelations && !d.factions[1].relations);
    SAME(d, pad94, 0x94);
    SAME(d, pad1d4, 0x1D4);
    SAME(d, pad1d8, 0x1D8);
    SAME(d, pad74, 0x74);
    SAME(d, pad1e4, 0x1E4);
    SAME(d, barkPlayerInteract, 0x1EC);
    SAME(d, pad1f0, 0x1F0);
    SAME(d, pad28, 0x28);
    CHECK(d.numFacts == 2 && same(d.facts[0].name, "bark") && d.facts[0].numValues == 3 && d.facts[0].values[2] == (0xA0000000 | FACTVALUES + 8));
    SAME(d.facts[0], type, FACTS + 4);
    CHECK(!d.facts[1].name && !d.facts[1].numValues && !d.facts[1].values);
    SAME(d, lookAtGains, 0x250);
    SAME(d, lookAtPlayerNear, 0x27C);
    SAME(d, lookAtPlayerNearSpecial, 0x280);
    SAME(d, pad284, 0x284);
    SAME(d, difficulties, 0x418);
    SAME(d, pad478, 0x478);
    CHECK(d.numBodyPartFactors == 2 && !std::memcmp(d.bodyPartFactors, source.data() + TUNINGS + 8, 16));
    SAME(d, headgear4Factor, 0x4A4);
    SAME(d, headgear2Factor, 0x4A8);
    SAME(d, pad4AC, 0x4AC);
    CHECK(d.numLookAtRules == 2 && same(d.lookAtRules[0].name, "bark") && !d.lookAtRules[1].name && d.numLookAtTunings == 2);
    for (uint32_t i = 0; i < 2; ++i) {
        SAME(d.lookAtRules[i], priority, RULES + i * 0x24 + 4);
        SAME(d.lookAtRules[i], part0, RULES + i * 0x24 + 0x10);
        SAME(d.lookAtRules[i], tuning, RULES + i * 0x24 + 0x20);
    }
    CHECK(!std::memcmp(d.lookAtTunings, source.data() + TUNINGS, 0x50));
    SAME(d, globalParamInit, 0x4C4);
    CHECK(d.numGoals == 2 && same(d.goals[0].name, "goal") && !d.goals[1].name && same(d.newGameMap, "map"));
    SAME(d.goals[0], pad4, GOALS + 4);
    SAME(d.goals[1], pad4, GOALS + 0x7C);
    CHECK(d.numScaleformStrings == 2 && same(d.scaleformStrings[0].string, "$ok") && d.scaleformStrings[0].stringId == 0xD1);
    CHECK(same(d.scaleformStrings[1].string, "$two") && d.scaleformStrings[1].stringId == 0xD2);
    CHECK(d.numBarksEvents == 3 && same(d.barkEvents[0], "bark") && !d.barkEvents[1] && same(d.barkEvents[2], "goal"));
}
static void check(GlobalPlayerInfo& d, const char* bytes, const char*, bool converted) {
    const auto source = player()[0].bytes;
    CHECK(!std::memcmp(d.pad4, source.data() + 4, 4) && !std::memcmp(d.pad4 + 8, source.data() + 12, sizeof d.pad4 - 8));
    if (converted) CHECK(!drm::word(d.pad4 + 4));
    SAME(d, fieldOfView, 0xC90);
    CHECK(d.numJensens == 3 && is(d.jensens, bytes + MODELS + 2));
    CHECK(d.jensens[0] == 11 && d.jensens[1] == 12 && d.jensens[2] == 13);
    CHECK(d.upgradeInfo->numAugmentations == 2);
    for (uint32_t i = 0; i < 2; ++i) CHECK(d.upgradeInfo->augmentations[i] == (0xA0000000 | AUGMENTATIONS + i * 4));
    CHECK(d.upgradeInfo->numInitialValues == 2 && is(d.upgradeInfo->initialValues, bytes + VALUES));
}
static void check(GlobalLoading& d, const char* bytes, const char* thing, bool converted) {
    const auto source = loading()[0].bytes;
    CHECK(!std::memcmp(d.unknown, source.data(), 8) && !std::memcmp(d.unknown10 + 4, source.data() + 0x14, 0x5C));
    CHECK(!std::memcmp(&d.highlight, source.data() + 0x70, 20) && !std::memcmp(d.unknown84, source.data() + 0x84, 0xC0));
    if (converted) CHECK(!drm::word(d.unknown10));
    CHECK(d.numMarks == 2 && is(d.marks[0], thing) && !d.marks[1]);
    CHECK(is(d.pp_defaultInputs, thing + 4));
    dtp::PPActiveSet* sets[] = {d.pp_cinefx, d.pp_animation, d.pp_scaleform, d.pp_health, d.pp_concussion, d.pp_gas,
                                d.pp_alcohol, d.pp_emp, d.pp_gamemenu, d.pp_xray};
    for (uint32_t i = 0; i < 10; ++i) CHECK(sets[i] == sets[i % 2]);
    CHECK(sets[0] != sets[1] && !d.pp_1C0 && same(sets[0]->name, "even") && same(sets[1]->name, "odd"));
    CHECK(sets[1]->alwaysActivePassCount == 1 && is(sets[1]->alwaysActivePassIndices, bytes + SETS + 0xA8) && sets[1]->dword50 == 9);
    SAME(d, dword14C, 0x14C);
    SAME(d, dword150, 0x150);
    SAME(d, inputIndex158, 0x158);
    SAME(d, inputIndex15C, 0x15C);
    SAME(d, dword160, 0x160);
    SAME(d, dword16C, 0x16C);
    SAME(d, dword178, 0x178);
    SAME(d, dword180, 0x180);
    SAME(d, dword188, 0x188);
    SAME(d, dword190, 0x190);
    SAME(d, dword198, 0x198);
    SAME(d, dword1A4, 0x1A4);
    SAME(d, dword1BC, 0x1BC);
}
static void check(dtp::PPVarPassTexBlobs& d, const char*, const char* thing, bool) {
    const auto source = effects()[0].bytes;
    CHECK(d.variables.size == 2 && d.passes.size == 2 && d.textures.size == 2);
    for (uint32_t i = 0; i < 2; ++i) {
        const char* name = i ? "two" : "one";
        auto& variable = d.variables.data[i];
        CHECK(same(variable.name, name));
        SAME(variable, format, VARS + i * 0x18 + 4);
        SAME(variable, packed, VARS + i * 0x18 + 8);
        SAME(variable, w, VARS + i * 0x18 + 0x14);
        auto& texture = d.textures.data[i];
        CHECK(same(texture.name, name));
        SAME(texture, dword4, TEXTURES + i * 0x1C + 4);
        SAME(texture, dword14, TEXTURES + i * 0x1C + 0x14);
        SAME(texture, byte18, TEXTURES + i * 0x1C + 0x18);
        auto& pass = d.passes.data[i];
        uint32_t at = PASSES + i * 0xA0;
        CHECK(same(pass.name, name) && pass.numPrePasses == (i ? 0 : 2) && is(pass.material, i ? nullptr : thing));
        SAME(pass, enabled, at + 0x0C);
        SAME(pass, gatePrePasses, at + 0x0F);
        SAME(pass, blendOverPrevious, at + 0x10);
        SAME(pass, variableIndices, at + 0x14);
        SAME(pass, textureIndices, at + 0x74);
        SAME(pass, scaleform, at + 0x98);
        SAME(pass, canBeDisabledThroughSettings, at + 0x99);
        SAME(pass, builtinShaderType, at + 0x9C);
        auto& prePass = d.passes.data[0].prePasses[i];
        at = PREPASSES + i * 0xA0;
        CHECK(same(prePass.name, i ? "one" : "two") && is(prePass.material, i ? nullptr : thing));
        SAME(prePass, outputTextureIndex, at + 4);
        SAME(prePass, clearColorScale, at + 0x10);
        SAME(prePass, enabled, at + 0x14);
        SAME(prePass, byte16, at + 0x16);
        SAME(prePass, variableIndices, at + 0x18);
        SAME(prePass, textureIndices, at + 0x78);
        SAME(prePass, builtinShaderType, at + 0x9C);
    }
    CHECK(!d.passes.data[1].prePasses);
}
#undef SAME

static int malformed;
static bool load(SectionRecord& record, const std::vector<Part>& parts) {
    auto bytes = build(parts);
    drm::Plan plan;
    CHECK(drm::decode(bytes.data(), bytes.size(), plan));
    return record.load<storage>(plan, bytes.data(), g_resolveSections, 1, [](uint32_t, ResolveSection&, uint32_t) {});
}

// The fixture, how to convert it, and where the result is
template<class Native, class T>
struct Suite {
    std::vector<Part> (*fixture)();
    std::unique_ptr<Native> (*convert)(const SectionRecord&, uintptr_t);
    T Native::*result;

    void run(const std::vector<Part>& parts, bool valid, const std::function<void(T&)>& expect = {}, bool compare = false) const {
        SectionRecord record;
        CHECK(load(record, parts));
        auto* payload = static_cast<char*>(record.get(0)->base());
        const std::vector<char> before(payload, payload + parts[0].bytes.size());
        auto converted = convert(record, reinterpret_cast<uintptr_t>(payload));
        CHECK(!!converted == valid);
        const auto* thing = static_cast<char*>(record.get(1)->base());
        if (compare) {
            check((*converted).*result, payload, thing, true);
            if (!native) check(*reinterpret_cast<T*>(payload), payload, thing, false);
        }
        if (valid && expect) expect((*converted).*result);
        converted.reset();
        CHECK(!std::memcmp(before.data(), payload, before.size()));
        malformed += !valid;
    }
    void edit(bool valid, const std::function<void(Part&)>& change, const std::function<void(T&)>& expect = {}) const {
        auto parts = fixture();
        change(parts[0]);
        run(parts, valid, expect);
    }
    // `arrays` are pointers to required blocks, `texts` to names, `counts` sizes of arrays
    void common(std::initializer_list<uint32_t> arrays, std::initializer_list<uint32_t> texts, std::initializer_list<uint32_t> counts, uint32_t bytes) const;
};

static void unlink(Part& p, uint32_t site) {
    auto& f = p.fixups[0];
    for (size_t i = 0; i < f.size(); i += 2) if (f[i] == site) { f.erase(f.begin() + i, f.begin() + i + 2); p.put(site, 0); return; }
    CHECK(false);
}
static void move(Part& p, uint32_t site, uint32_t offset) { unlink(p, site); p.local(site, offset); }

template<class Native, class T>
void Suite<Native, T>::common(std::initializer_list<uint32_t> arrays, std::initializer_list<uint32_t> texts, std::initializer_list<uint32_t> counts, uint32_t bytes) const {
    for (int i = 0; i < 2; ++i) run(fixture(), true, {}, true); // unload and reload
    for (uint32_t site : arrays) {
        edit(false, [=](Part& p) { unlink(p, site); });
        edit(false, [=](Part& p) { move(p, site, bytes - 1); });  // unaligned
        edit(false, [=](Part& p) { move(p, site, bytes - 4); });  // leaves the section
        edit(false, [=](Part& p) { unlink(p, site); p.put(site, 4); }); // offset without a relocation
    }
    for (uint32_t site : texts) {
        edit(false, [=](Part& p) { unlink(p, site); p.put(site, 4); });
        edit(false, [=](Part& p) { move(p, site, bytes - 4); p.put(bytes - 4, 0x41414141); }); // endless
    }
    for (uint32_t site : counts) {
        edit(false, [=](Part& p) { p.put(site, 5000); });
        edit(false, [=](Part& p) { p.put(site, UINT32_MAX); });
    }
    SectionRecord record;
    CHECK(load(record, fixture()) && !convert(record, 0) && !convert(record, reinterpret_cast<uintptr_t>(&record)));
    CHECK(!convert(record, reinterpret_cast<uintptr_t>(record.get(0)->base()) + bytes - 4));
}

// Without any content, and the same one word shorter
template<class Native, class T>
static void checkSize(const Suite<Native, T>& suite, uint32_t size, bool valid) {
    suite.run({Part{7, 8, std::vector<char>(size)}, thing()}, valid);
    suite.run({Part{7, 8, std::vector<char>(size - 4)}, thing()}, false);
}

static void checkLayouts() {
    Suite<NativeGlobalDatabase, GlobalDatabase> db{database, convertGlobalDatabase, &NativeGlobalDatabase::data};
    db.common({0x0C, 0x14, 0x24, 0x70, 0x8C, 0x1E0, 0x278}, {0x1D0, GOALS, STRINGS, BARKS, RULES, FACTS, FACTIONS}, {0x08, 0x10, 0x20, 0x6C, 0x90, 0x1DC, 0x274, FACTS + 0x10, FACTIONS + 0x10}, DBBYTES);
    checkSize(db, 0x5B0, true);
    db.edit(false, [](Part& p) { unlink(p, STRINGS + 8); }); // every string is needed
    db.edit(true, [](Part& p) {
        for (uint32_t site : {0x0C, 0x24, 0x70, 0x8C, 0x1E0, 0x1D0, 0x278}) unlink(p, site);
        for (uint32_t site : {0x08, 0x20, 0x6C, 0x90, 0x1DC, 0x274}) p.put(site, 0);
    }, [](GlobalDatabase& d) { CHECK(!d.facts && !d.lookAtRules && !d.lookAtTunings && !d.goals && !d.scaleformStrings && !d.barkEvents && !d.newGameMap); });

    Suite<NativeGlobalPlayerInfo, GlobalPlayerInfo> info{player, convertGlobalPlayerInfo, &NativeGlobalPlayerInfo::data};
    info.common({0x00, 0xE4C, UPGRADES + 4, UPGRADES + 12}, {}, {0xE48, UPGRADES, UPGRADES + 8}, PLBYTES);
    checkSize(info, 0xE50, false); // needs upgrades
    info.edit(true, [](Part& p) { p.put(0xE48, 0); unlink(p, 0xE4C); p.put(UPGRADES, 0); unlink(p, UPGRADES + 4); p.put(UPGRADES + 8, 0); unlink(p, UPGRADES + 12); });

    Suite<NativeGlobalLoading, GlobalLoading> load{loading, convertGlobalLoading, &NativeGlobalLoading::data};
    checkSize(load, 0x1C4, true);
    load.common({}, {SETS, SETS + 0x58}, {SETS + 0x10, SETS + 0x58 + 0x10}, LOBYTES);
    for (uint32_t i = 0; i < 10; ++i) {
        load.edit(false, [=](Part& p) { unlink(p, setSites[i]); p.put(setSites[i], SETS); });
        load.edit(false, [=](Part& p) { move(p, setSites[i], LOBYTES - 0x54); });
    }
    load.edit(true, [](Part& p) { for (uint32_t i = 0; i < 10; ++i) unlink(p, setSites[i]); }, [](GlobalLoading& d) { CHECK(!d.pp_cinefx && !d.pp_xray); });

    Suite<NativeVarPassTex, dtp::PPVarPassTexBlobs> fx{effects, convertVarPassTex, &NativeVarPassTex::blobs};
    checkSize(fx, 0x18, true);
    fx.common({0x04, 0x0C, 0x14, PASSES + 8}, {VARS, PASSES + 0xA0, PREPASSES + 0xA0, TEXTURES}, {0x00, 0x08, 0x10, PASSES + 4}, FXBYTES);
    fx.edit(false, [](Part& p) { p.put(PASSES + 0xA0 + 0x94, 0); p.put(PASSES + 0xA8, 0); p.put(PREPASSES + 0xA0 + 0x98, 4); }); // material
    auto many = [](uint32_t count) {
        return [=](Part& p) {
            p.bytes.resize(FXBYTES + count * 0xA0);
            p.put(0x08, count);
            move(p, 0x0C, FXBYTES);
        };
    };
    fx.edit(true, many(32));
    fx.edit(false, many(33)); // PPManager has 32 bits
    fx.edit(true, [](Part& p) { for (uint32_t site : {0x00, 0x08, 0x10}) p.put(site, 0), unlink(p, site + 4); },
            [](dtp::PPVarPassTexBlobs& d) { CHECK(!d.variables.data && !d.passes.data && !d.textures.data); });
}

// An object whose data is the first of `parts`
static std::vector<Part> object(uint32_t id, std::vector<Part> parts) {
    Part o{11, id, std::vector<char>(0x90)}, base{7, 500 + id, std::vector<char>(0x130)};
    const uint32_t first = 2;
    o.cross(0, 1, 0);
    base.cross(0xBC, first, 0);
    // The other parts refer to each other by position
    for (auto& p : parts) {
        auto& f = p.fixups[1];
        for (size_t i = 0; i < f.size(); i += 2) f[i] += first;
    }
    parts.insert(parts.begin(), {o, base});
    return parts;
}
static std::string path(const char* name) { return std::string(pathPrefix) + name + ".drm"; }
static void writeFile(const char* name, const std::vector<Part>& parts) {
    const auto bytes = build(parts);
    FILE* f = std::fopen(path(name).c_str(), "wb");
    CHECK(f && std::fwrite(bytes.data(), 1, bytes.size(), f) == bytes.size() && !std::fclose(f));
}
static ResolveObject* loadFile(const char* name) {
    auto* r = ResolveObject::create(path(name).c_str(), nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, 0, FileRequest::NORMAL);
    disk.processAll();
    return r;
}

// Loads the objects like Main.cpp and spinnycube.cpp do, then reads them with the engine
static void checkEngine() {
    std::snprintf(buildType, sizeof buildType, "icg%lu", GetCurrentProcessId());
    std::snprintf(pathPrefix, sizeof pathPrefix, "%s\\", buildType);
    CHECK(CreateDirectoryA(buildType, nullptr));
    ensureObjectManager();
    readAndParseObjectList();

    auto globalLoading = object(3, loading());
    globalLoading.push_back(effects()[0]);
    writeFile("database", object(1, database()));
    writeFile("player", object(2, player()));
    writeFile("loading", globalLoading);

    for (int pass = 0; pass < 2; ++pass) { // unload and reload
        CHECK(!getGlobalDatabase(nullptr) && !getGlobalPlayerInfo(getByObjectListIndex(2)) && !getGlobalLoading(nullptr).loading);
        requestObjectNormal(1);
        requestObjectNormal(2);
        CHECK(!getGlobalDatabase(getByObjectListIndex(1)) && !getControllerFactory(getByObjectListIndex(1))); // not loaded yet
        disk.processAll();
        globalDatabase = getGlobalDatabase(getByObjectListIndex(1));
        globalPlayerInfo = getGlobalPlayerInfo(getByObjectListIndex(2));
        CHECK(globalDatabase && globalPlayerInfo);
        auto* payload = static_cast<char*>(DTPDataSection::getPointer(DATABASE));
        CHECK(is(globalDatabase, payload) == !native);
        check(*globalDatabase, payload, nullptr, native);
        check(*globalPlayerInfo, static_cast<char*>(DTPDataSection::getPointer(PLAYER)), nullptr, native);
        CHECK(getGlobalDatabase(getByObjectListIndex(1)) == globalDatabase); // converted once

        // Reads two words of any data
        const auto scripts = getDefaultScripts(getByObjectListIndex(1));
        CHECK(!std::memcmp(&scripts.instance, database()[0].bytes.data() + 0xBC, 4) && !std::memcmp(&scripts.unit, database()[0].bytes.data() + 0xC0, 4) &&
            !std::memcmp(&scripts.globals, database()[0].bytes.data() + 0xC4, 4));
        CHECK(!getControllerFactory(nullptr) && getControllerFactory(getByObjectListIndex(1)) == drm::word(database()[0].bytes.data()));
        CHECK(!getDefaultScripts(nullptr).instance && !getDefaultScripts(nullptr).unit);

        ScaleformManager::Initialize();
        CHECK(same(ScaleformManager::LookupString("$ok"), "found"));
        {
            AugmentationSystem augmentations;
            CHECK(augmentations.upgrades[kWirelessInteractionMaxRange]->getFloat() == 3);
            CHECK(augmentations.upgrades[kMarksNumber]->getUint32() == 77);
            const UpgradeInfo& info = *globalPlayerInfo->upgradeInfo;
            CHECK(AugmentationSystem::s_instance == &augmentations && info.numOverrides == 3 && info.numEffects == 2);
            CHECK(info.effects[0].duration == 1 && info.effects[0].flags == 0x101 && info.effects[1].id == 5 && info.effects[1].duration == -1);
            CHECK(globalPlayerInfo->fallInputMap == 51 && globalPlayerInfo->pacificFallInputMap == 52);
            CHECK(augmentations.getFloat(kEnergyRechargeRate) == 3);
            augmentations.Override(info);
            CHECK(augmentations.getFloat(kEnergyRechargeRate) == 0 && augmentations.getUint(kMarksNumber) == 5 && augmentations.getFloat(kEnergyRegenDelay) == 5);
            augmentations.EndOverride();
            CHECK(augmentations.getFloat(kEnergyRechargeRate) == 3 && augmentations.getUint(kMarksNumber) == 77);
        }
        cdc::Vector params[11];
        ApplyGlobalParams(params, &globalDatabase->globalParamInit);
        CHECK(params[0].x == 0 && params[10].x == 5 && !std::memcmp(&params[10], database()[0].bytes.data() + 0x4C4 + 0xB0, 16));
        const auto unpacked = globalDatabase->globalParamInit.packedVectors[0].unpack();
        CHECK(!std::memcmp(&params[1], &unpacked, 16) && (unpacked.x != 0 || unpacked.y != 0 || unpacked.z != 0 || unpacked.w != 0));

        auto* r = loadFile("loading");
        const auto [data, fx] = getGlobalLoading(r);
        CHECK(data && fx && getGlobalLoading(r).effects == fx && getGlobalLoading(r).loading == data); // converted once
        const auto* thing = static_cast<char*>(generic.GetBasePointer(generic.FindResource(THING)));
        check(*data, static_cast<char*>(DTPDataSection::getPointer(LOADING)), thing, native);
        check(*fx, static_cast<char*>(DTPDataSection::getPointer(EFFECTS)), thing, native);
        CHECK(r->Release() == 0);
        releaseObject(1);
        releaseObject(2);
        CHECK(!getByObjectListIndex(1) && !getByObjectListIndex(2));
        for (uint32_t id : {DATABASE, PLAYER, LOADING, EFFECTS}) CHECK(!DTPDataSection::getPointer(id));
    }

    // Missing data, missing effects, and malformed ones on x64
    auto empty = object(3, loading());
    empty[1].fixups[1].clear();
    empty[1].put(0xBC, 0);
    empty.push_back(effects()[0]);
    writeFile("nodata", empty);
    writeFile("noeffects", object(3, loading()));
    globalLoading.back().put(PASSES + 4, 5000);
    writeFile("badeffects", globalLoading);
    globalLoading = object(3, loading());
    globalLoading[2].put(SETS + 0x10, 5000);
    globalLoading.push_back(effects()[0]);
    writeFile("badloading", globalLoading);
    for (auto name : {"nodata", "noeffects", "badeffects", "badloading", "absent"}) {
        if (!native && *name == 'b') continue; // x86 does not check
        auto* r = loadFile(name);
        for (int i = 0; i < 2; ++i) {
            const auto [data, fx] = getGlobalLoading(r);
            CHECK(!data && !fx);
        }
        if (*name != 'a') CHECK(r->Release() == 0);
    }
    for (auto name : {"database", "player", "loading", "nodata", "noeffects", "badeffects", "badloading"}) CHECK(DeleteFileA(path(name).c_str()));
    CHECK(RemoveDirectoryA(buildType));
}

int main() {
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    checkLayouts();
    checkEngine();
    std::printf("%zu-bit global data conversion passed, %d malformed cases\n", sizeof(void*) * 8, malformed);
}
