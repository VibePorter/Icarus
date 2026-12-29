#include "render.h"
#include "cdcFile/FileHelpers.h"
#include "cdcFile/HackFileSystem.h"
#include "cdcGameShell/cdcGameShell.h"
#include "cdcObjects/ObjectManager.h"
#include "cdcResource/DTPDataSection.h"
#include "cdcResource/Resolve.h"
#include "cdcResource/ResolveObject.h"
#include "cdcSound/sfxmarker.h"
#include "cdcWorld/Instance.h"
#include "cdcWorld/InstanceManager.h"
#include "cdcWorld/IntroExtraDataConvert.h"
#include "cdcWorld/LevelConvert.h"
#include "cdcWorld/SceneLayer.h"
#include "game/dtp/objecttypes/globalplayerinfo.h"
#include <functional>
#include <string>
#include <windows.h>
#undef FindResource

using dtp::ADMD;
using dtp::IMFRef;
using dtp::Intro;
using dtp::UnitData;
using PostProcessing = UnitData::PostProcessing;

// Stand-ins for the scene, instances and startup. The unit is streamed in by stream.cpp itself.
char pathPrefix[36]{}, buildType[16]{};
static uint16_t jensens[] = {0, 2};
static GlobalPlayerInfo playerInfo;
GlobalPlayerInfo* globalPlayerInfo = &playerInfo;

static std::vector<std::string> introduced;
static uint32_t markersCreated;
Instance* InstanceManager::s_chain = nullptr;
Instance* Instance::IntroduceInstance(Intro* intro, int16_t unit, bool) {
    introduced.push_back(std::to_string(intro->uniqueID) + "/" + std::to_string(intro->objectListIndex) + "/" + std::to_string(unit));
    return nullptr;
}
void Instance::ReallyRemoveInstance() {}
static StreamingCallback* streaming;
void SceneLayer::AddStreamingCallback(StreamingCallback* callback) { streaming = callback; }
void SceneLayer::PreStreamIn(StreamUnit*) {}
void SceneLayer::PostStreamIn(StreamUnit* unit) { streaming->UnitLoaded(unit); }
void SceneLayer::StreamOut(StreamUnit* unit) { streaming->UnitDumped(unit); }

namespace cdc {
static HackFileSystem disk;
static GenericSection generic;
static DTPDataSection dtpHandler;
ResolveSection* g_resolveSections[16] = {&generic, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, &dtpHandler};
FileSystem* getDefaultFileSystem() { return &disk; }
void GameShell::LOAD_UnitFileName(char* name, const char* unit) { std::sprintf(name, "%s%s.drm", pathPrefix, unit); }
void GameShell::LOAD_ObjectFileName(char* name, const char* object) { std::sprintf(name, "%s%s.drm", pathPrefix, object); }
int32_t Resolve::Release(ResolveObject*& object) {
    if (object && object->Release() == 0) object = nullptr;
    return 0;
}
void SFXMARKER_Create(dtp::sfxmarker*) { ++markersCreated; }
char* FSHelper_ReadFile(const char* path) {
    FILE* f = std::fopen(path, "rb");
    if (!f) return nullptr; // optional name list
    auto* bytes = new char[4096]{};
    std::fread(bytes, 1, 4095, f);
    std::fclose(f);
    return bytes;
}
}

constexpr uint32_t LEVEL = 0, ADMDAT = 0x60, INTROS = 0x110, IMFS = 0x260, OVERRIDES = 0x380, FIXEDAT = 0x390, UNIT = 0x3D0,
                   POST = 0x518, ACTIVE = 0x648, LINKS = 0x6A0, INDICES = 0x6C0, TERRAINAT = 0x6E0, PORTAL = 0x710, GROUP = 0x810,
                   GROUPHEADER = 0x830, STREAMS = 0x84C, CELLS = 0x860, CELL = 0x864, CELLHEADER = 0x88C, MARKERS = 0x8F0,
                   MARKERAT = 0x900, EXTRA = 0x940, TEXT = 0x970, BYTES = 0x990;
constexpr uint32_t THING = 61, OTHERGROUP = 0x10, THINGBYTES = 0x24;
constexpr uint32_t introAt(uint32_t i) { return INTROS + i * 0x70; }
constexpr uint32_t imfAt(uint32_t i) { return IMFS + i * 0x90; }
constexpr uint32_t lists[] = {0x10, 0x28, 0x30, 0x38, 0x40, 0x48}; // of the active set

static void zero(Part& p, uint32_t begin, uint32_t end) { for (; begin < end; begin += 4) p.put(begin, 0); }

// Words without a meaning have a value that tells where they are.
static std::vector<Part> fixture() {
    Part p{7, 5, std::vector<char>(BYTES)}, x{0, THING, std::vector<char>(THINGBYTES)};
    for (uint32_t at = 0; at < GROUP; at += 4) p.put(at, 0xA0000000 | at);
    p.local(LEVEL, TERRAINAT);
    p.local(LEVEL + 0x08, TEXT); // unknown, but a pointer
    p.put(LEVEL + 0x18, 33);
    p.local(LEVEL + 0x2C, UNIT);
    p.local(LEVEL + 0x30, ADMDAT);
    p.local(LEVEL + 0x50, GROUP);

    p.local(ADMDAT + 0x10, TEXT); // unknown, but a pointer
    p.put(ADMDAT + 0x14, 3);
    p.local(ADMDAT + 0x18, INTROS);
    p.cross(ADMDAT + 0x4C, 1, 4); // unknown layout
    p.put(ADMDAT + 0x58, 3);
    p.local(ADMDAT + 0x5C, MARKERS);
    p.local(ADMDAT + 0x60, MARKERAT);
    p.put(ADMDAT + 0xA4, 2);
    p.local(ADMDAT + 0xA8, IMFS);

    const uint32_t objects[] = {1, 0x12, 3};
    for (uint32_t i = 0; i < 3; ++i) {
        const uint32_t at = introAt(i);
        p.put(at + 0x30, 0xBBBB0000 | objects[i]);
        p.put(at + 0x38, 100 + i);
        p.put(at + 0x3C, 0);
        zero(p, at + 0x44, at + 0x48);
        zero(p, at + 0x5C, at + 0x60);
    }
    p.local(introAt(1) + 0x44, EXTRA);
    p.cross(introAt(2) + 0x44, 1, 4);
    p.local(introAt(0) + 0x5C, STREAMS);
    p.cross(introAt(1) + 0x5C, 1, OTHERGROUP); // not in the table
    p.put(introAt(2) + 0x50, THING);
    p.fixups[2].push_back((introAt(2) + 0x50) / 4 | 0 << 25); // a handle

    zero(p, imfAt(0) + 0x40, imfAt(0) + 0x50);
    p.local(imfAt(0) + 0x40, FIXEDAT);
    p.local(imfAt(0) + 0x44, TEXT);
    p.put(imfAt(0) + 0x48, 0x777);
    p.local(imfAt(0) + 0x4C, TEXT + 6);
    p.put(imfAt(0) + 0x70, 2);
    p.local(imfAt(0) + 0x74, OVERRIDES);
    zero(p, imfAt(1) + 0x40, imfAt(1) + 0x50);
    zero(p, imfAt(1) + 0x70, imfAt(1) + 0x78);
    for (uint32_t i = 0; i < 2; ++i) zero(p, imfAt(i) + 0x84, imfAt(i) + 0x8C); // run time
    p.byId(OVERRIDES + 4, 0, THING);
    p.byId(OVERRIDES + 12, 0, 999); // absent material

    p.local(UNIT, TEXT + 6);
    p.local(UNIT + 0x144, POST);
    p.local(POST + 0x11C, ACTIVE);
    p.local(ACTIVE, TEXT);
    p.cross(ACTIVE + 4, 1, 0);
    p.put(ACTIVE + 8, 1);
    p.local(ACTIVE + 0xC, LINKS);
    p.cross(ACTIVE + 0x1C, 1, 8); // unknown layout
    zero(p, ACTIVE + 0x24, ACTIVE + 0x28);
    for (uint32_t i = 0; i < 6; ++i) {
        p.put(ACTIVE + lists[i], i);
        p.local(ACTIVE + lists[i] + 4, INDICES + i * 4); // the first one is empty
    }

    p.put(TERRAINAT, 1 << 16 | 0xCCC);
    p.local(TERRAINAT + 4, PORTAL);
    p.cross(TERRAINAT + 0xC, 1, 12);
    zero(p, TERRAINAT + 0x10, TERRAINAT + 0x14);
    p.cross(TERRAINAT + 0x18, 1, 16);
    p.cross(TERRAINAT + 0x20, 1, 20);
    zero(p, PORTAL + 0x90, PORTAL + 0x94);

    p.local(GROUP, GROUPHEADER);
    p.local(GROUP + 0xC, STREAMS);
    p.local(GROUP + 0x14, CELLS);
    p.put(GROUPHEADER, 1);
    p.put(GROUPHEADER + 4, 1);
    p.put(GROUPHEADER + 0xC, 1);
    p.local(STREAMS, TEXT);
    p.local(CELLS, CELL);
    p.local(CELL, CELLHEADER);
    p.local(CELLHEADER, TEXT + 6);
    p.local(CELLHEADER + 0x50, STREAMS);

    p.local(MARKERS, MARKERAT);
    p.local(MARKERS + 4, MARKERAT); // shared
    p.cross(MARKERS + 8, 0, MARKERAT);
    p.put(MARKERAT + 0x20, 0x4D);
    p.put(EXTRA, 0x40B);
    p.put(EXTRA + 0x2C, 1);
    std::memcpy(p.bytes.data() + TEXT, "first\0units\\box", 16);
    x.put(OTHERGROUP + 4, 9);
    return {p, x};
}

static bool is(const void* a, const void* b) { return a == b; }

// Expectations for the payload used in place and for the converted level
static void check(Level& level, const char* bytes, const char* thing, bool converted) {
    const auto source = fixture()[0].bytes;
#define SAME(object, member, at) CHECK(!std::memcmp(&(object).member, source.data() + (at), sizeof((object).member)))
    SAME(level, float4, 0x04);
    SAME(level, dwordC, 0x0C);
    SAME(level, version, 0x10);
    CHECK(level.streamUnitID == 33);
    SAME(level, dword28, 0x28);
    SAME(level, dword34, 0x34);
    SAME(level, dword4C, 0x4C);

    ADMD& admd = *level.admdData;
    SAME(admd, numLightTable4, ADMDAT);
    SAME(admd, numLightTable10, ADMDAT + 0x0C);
    SAME(admd, smallerObjects, ADMDAT + 0x1C);
    SAME(admd, dword44, ADMDAT + 0x44);
    SAME(admd, num_signals, ADMDAT + 0x48);
    SAME(admd, dword50, ADMDAT + 0x50);
    SAME(admd, dword54, ADMDAT + 0x54);
    SAME(admd, dword64, ADMDAT + 0x64);
    SAME(admd, dwordA0, ADMDAT + 0xA0);
    SAME(admd, dwordAC, ADMDAT + 0xAC);
    CHECK(is(admd.signals, thing + 4) && admd.numObjects == 3 && admd.numIMFRefs == 2 && admd.m_SfxMarkerCount == 3);
    if (converted) CHECK(!level.dword8_deref2C && !admd.lightTable10 && !admd.SfxMarkers); // pointers without a type
    auto** markers = admd.m_ppSfxMarkers;
    CHECK(markers[0] == markers[1] && markers[0] == markers[2] && markers[0]->dword20 == 0x4D && !markers[0]->numSounds);

    for (uint32_t i = 0; i < 3; ++i) {
        Intro& intro = admd.objects[i];
        const uint32_t at = introAt(i);
        SAME(intro, rotation, at);
        SAME(intro, position, at + 0x10);
        SAME(intro, scale, at + 0x20);
        SAME(intro, objectListIndex, at + 0x30);
        SAME(intro, word32, at + 0x32);
        SAME(intro, uniqueID, at + 0x38);
        SAME(intro, field3C, at + 0x3C);
        SAME(intro, field40, at + 0x40);
        SAME(intro, field43, at + 0x43);
        SAME(intro, field48, at + 0x48);
        if (i < 2) SAME(intro, m_scriptTypeID, at + 0x50);
        SAME(intro, field58_extraData2, at + 0x58);
        SAME(intro, field_60, at + 0x60);
    }
    CHECK(!admd.objects[0].extraData1 && is(admd.objects[1].extraData1, bytes + EXTRA) && is(admd.objects[2].extraData1, thing + 4));
    CHECK(admd.objects[2].m_scriptTypeID == generic.FindResource(THING));

    CellGroupData& cells = *level.pSceneData;
    CHECK(cells.header->numTotalCells == 1 && !std::strcmp(cells.cells[0]->pHeader->name, "units\\box"));
    CHECK(admd.objects[0].sceneCellIdent == cells.streamgroups && cells.cells[0]->pHeader->streamGroup50 == cells.streamgroups);
    CHECK(admd.objects[1].sceneCellIdent->numCells == 9 && !admd.objects[2].sceneCellIdent);

    for (uint32_t i = 0; i < 2; ++i) {
        IMFRef& ref = admd.imfrefs[i];
        const uint32_t at = imfAt(i);
        SAME(ref, m_transform, at);
        SAME(ref, dtpID, at + 0x48);
        SAME(ref, crc32, at + 0x50);
        SAME(ref, byte57, at + 0x57);
        SAME(ref, dword6C, at + 0x6C);
        SAME(ref, m_numOverrideMaterials, at + 0x70);
        SAME(ref, dword78, at + 0x78);
        SAME(ref, dword80, at + 0x80);
        SAME(ref, engine_cellNamePtr, at + 0x8C);
        CHECK(!ref.m_pData && !ref.m_pResolveObject);
    }
    IMFRef& ref = admd.imfrefs[0];
    CHECK(is(ref.m_pFixedTransform, bytes + FIXEDAT) && !std::strcmp(ref.m_debugName, "first") && !std::strcmp(ref.m_imfDRMName, "units\\box"));
    SAME(ref.m_overrideMaterials[0], m_sourceMaterialID, OVERRIDES);
    SAME(ref.m_overrideMaterials[1], m_sourceMaterialID, OVERRIDES + 8);
    CHECK(is(ref.m_overrideMaterials[0].m_pDestMaterial, thing) && !ref.m_overrideMaterials[1].m_pDestMaterial);
    CHECK(!admd.imfrefs[1].m_pFixedTransform && !admd.imfrefs[1].m_debugName && !admd.imfrefs[1].m_imfDRMName && !admd.imfrefs[1].m_overrideMaterials);

    UnitData& unit = *level.unitData;
    CHECK(!std::strcmp(unit.name, "units\\box"));
    SAME(unit, dword4, UNIT + 4);
    SAME(unit, depthData, UNIT + 0x10);
    SAME(unit, dword50, UNIT + 0x50);
    SAME(unit, m_scriptTypeID, UNIT + 0x60);
    SAME(unit, dword140, UNIT + 0x140);
    PostProcessing& post = *unit.postprocessing;
    SAME(post, gap0, POST);
    SAME(post, ssaoMaterial_A, POST + 0x14);
    SAME(post, ssaoMaterials_inUse, POST + 0x20);
    SAME(post, globalParamInit, POST + 0x24);
    SAME(post, gap110, POST + 0x110);
    SAME(post, dword120, POST + 0x120);
    SAME(post, dword12C, POST + 0x12C);
    dtp::PPActiveSet& set = *post.ppactiveset;
    CHECK(!std::strcmp(set.name, "first") && set.numLinks == 1 && is(set.links, bytes + LINKS));
    CHECK(is(set.varPassTex, converted ? nullptr : thing) && is(set.dword1C, thing + 8) && !set.dword24);
    const uint32_t counts[] = {set.alwaysActivePassCount, set.dof1PassCount, set.dof2PassCount,
                               set.antialiasPassCount, set.antialias2PassCount, set.neverActivePassCount};
    const uint32_t* indices[] = {set.alwaysActivePassIndices, set.dof1PassIndices, set.dof2PassIndices,
                                 set.antialiasPassIndices, set.antialias2PassIndices, set.neverActivePassIndices};
    for (uint32_t i = 0; i < 6; ++i) CHECK(counts[i] == i && is(indices[i], bytes + INDICES + i * 4));
    SAME(set, dword18, ACTIVE + 0x18);
    SAME(set, dword20, ACTIVE + 0x20);
    SAME(set, dword50, ACTIVE + 0x50);
    SAME(set, float54, ACTIVE + 0x54);

    ::Terrain& terrain = *level.terrain;
    CHECK(terrain.word0 == 0xCCC && terrain.num_signalConnections == 1 && is(terrain.pptrC, thing + 12) && !terrain.ptr10);
    CHECK(is(terrain.matricesAndCDLinks, thing + 16) && is(terrain.collisionData, thing + 20));
    SAME(terrain, countWaterSurfaces, TERRAINAT + 8);
    SAME(terrain, numMatricesAndCDLinks, TERRAINAT + 0x14);
    SAME(terrain, numCollisionData, TERRAINAT + 0x1C);
    StreamUnitPortal& portal = *terrain.signalConnections;
    SAME(portal, name, PORTAL);
    SAME(portal, word84, PORTAL + 0x84);
    SAME(portal, dword8C, PORTAL + 0x8C);
    SAME(portal, dword94, PORTAL + 0x94);
    SAME(portal, paddingC0, PORTAL + 0xC0);
    CHECK(!portal.resolveObject90_maybe);
#undef SAME
}

static bool load(SectionRecord& record, const std::vector<Part>& parts) {
    auto bytes = build(parts);
    drm::Plan plan;
    CHECK(drm::decode(bytes.data(), bytes.size(), plan));
    return record.load<storage>(plan, bytes.data(), g_resolveSections, 1, [](uint32_t, ResolveSection&, uint32_t) {});
}

using Check = std::function<void(Level&, const char*, const char*)>;
static int malformed;
static void run(const std::vector<Part>& parts, bool valid, const Check& expect = {}) {
    SectionRecord record;
    CHECK(load(record, parts));
    auto* payload = static_cast<char*>(record.get(0)->base());
    const std::vector<char> before(payload, payload + parts[0].bytes.size());
    const auto level = convertLevel(record, reinterpret_cast<uintptr_t>(payload));
    CHECK(!!level == valid);
    if (valid && expect) expect(level->level, payload, static_cast<char*>(record.get(1)->base()));
    CHECK(!std::memcmp(before.data(), payload, before.size()));
    CHECK(!native || before == parts[0].bytes);
    malformed += !valid;
}

static void unlink(Part& p, uint32_t site) {
    auto& f = p.fixups[0];
    for (size_t i = 0; i < f.size(); i += 2) if (f[i] == site) { f.erase(f.begin() + i, f.begin() + i + 2); p.put(site, 0); return; }
    CHECK(false);
}
static void move(Part& p, uint32_t site, uint32_t offset) { unlink(p, site); p.local(site, offset); }
static void stray(Part& p, uint32_t site, uint32_t offset) { unlink(p, site); p.put(site, offset); }
static void edit(bool valid, const std::function<void(Part&)>& change, const Check& expect = {}) {
    auto parts = fixture();
    change(parts[0]);
    run(parts, valid, expect);
}

static void checkLayout() {
    for (int i = 0; i < 2; ++i) { // unload and reload
        run(fixture(), true, [](Level& level, const char* bytes, const char* thing) {
            check(level, bytes, thing, true);
            if (!native) check(*reinterpret_cast<Level*>(const_cast<char*>(bytes)), bytes, thing, false);
        });
        CHECK(!DTPDataSection::getPointer(5));
    }

    edit(true, [](Part& p) { // as little as the engine accepts
        for (uint32_t site : {LEVEL, LEVEL + 0x2C, LEVEL + 0x50, ADMDAT + 0x18, ADMDAT + 0x5C, ADMDAT + 0xA8}) unlink(p, site);
        for (uint32_t site : {0x14, 0x58, 0xA4}) p.put(ADMDAT + site, 0);
    }, [](Level& level, const char*, const char*) {
        ADMD& admd = *level.admdData;
        CHECK(!level.terrain && !level.unitData && !level.pSceneData && !admd.objects && !admd.m_ppSfxMarkers && !admd.imfrefs);
    });
    edit(true, [](Part& p) { unlink(p, LEVEL + 0x50); }, [](Level& level, const char*, const char*) { // intros only
        CHECK(!level.pSceneData && !std::strcmp(level.admdData->objects[0].sceneCellIdent->name, "first"));
        CHECK(level.admdData->objects[1].sceneCellIdent->numCells == 9);
    });
    edit(true, [](Part& p) { unlink(p, UNIT + 0x144); }, [](Level& level, const char*, const char*) { CHECK(!level.unitData->postprocessing); });
    edit(true, [](Part& p) { unlink(p, POST + 0x11C); }, [](Level& level, const char*, const char*) { CHECK(!level.unitData->postprocessing->ppactiveset); });
    edit(true, [](Part& p) { unlink(p, introAt(1) + 0x44); });                      // the engine skips it
    edit(true, [](Part& p) { p.put(EXTRA, 0x40C); move(p, introAt(1) + 0x44, BYTES - 4); p.put(BYTES - 4, 0x40C); });
    edit(true, [](Part& p) { p.put(TERRAINAT, 0); unlink(p, TERRAINAT + 4); }, [](Level& level, const char*, const char*) { CHECK(!level.terrain->signalConnections); });

    auto bad = [](const std::function<void(Part&)>& change) { edit(false, change); };
    for (uint32_t site : {LEVEL, LEVEL + 0x2C, LEVEL + 0x30, LEVEL + 0x50, ADMDAT + 0x18, ADMDAT + 0x5C, ADMDAT + 0xA8, MARKERS,
                          introAt(1) + 0x44, introAt(0) + 0x5C, imfAt(0) + 0x40, imfAt(0) + 0x44, imfAt(0) + 0x4C, imfAt(0) + 0x74,
                          UNIT, UNIT + 0x144, POST + 0x11C, ACTIVE, ACTIVE + 0xC, ACTIVE + 0x14, ACTIVE + 0x4C, TERRAINAT + 4})
        bad([=](Part& p) { stray(p, site, TEXT); });                                // offset without a relocation
    for (uint32_t site : {LEVEL, LEVEL + 0x2C, LEVEL + 0x30, LEVEL + 0x50, ADMDAT + 0x18, ADMDAT + 0x5C, ADMDAT + 0xA8, MARKERS,
                          introAt(1) + 0x44, introAt(0) + 0x5C, imfAt(0) + 0x40, imfAt(0) + 0x74, UNIT + 0x144, POST + 0x11C, ACTIVE + 0xC,
                          ACTIVE + 0x4C, TERRAINAT + 4}) {
        bad([=](Part& p) { move(p, site, BYTES - 8); if (site == introAt(1) + 0x44) p.put(BYTES - 8, 0x40B); }); // leaves the section
        if (site != introAt(1) + 0x44) bad([=](Part& p) { move(p, site, BYTES - 0x200 + 2); }); // unaligned
    }
    for (uint32_t site : {LEVEL + 0x30, ADMDAT + 0x18, ADMDAT + 0x5C, ADMDAT + 0xA8, MARKERS, imfAt(0) + 0x74, ACTIVE + 0xC, ACTIVE + 0x4C,
                          TERRAINAT + 4})
        bad([=](Part& p) { unlink(p, site); });                                     // required
    for (uint32_t site : {ADMDAT + 0x14, ADMDAT + 0x58, ADMDAT + 0xA4, imfAt(0) + 0x70, ACTIVE + 8}) {
        bad([=](Part& p) { p.put(site, 5000); });
        bad([=](Part& p) { p.put(site, UINT32_MAX); });
    }
    for (uint32_t offset : lists) bad([=](Part& p) { p.put(ACTIVE + offset, 5000); });
    bad([](Part& p) { p.put(TERRAINAT, 9 << 16); });
    bad([](Part& p) { p.put(ADMDAT + 0x14, 0); stray(p, ADMDAT + 0x18, INTROS); }); // even if it is empty
    bad([](Part& p) { p.bytes.resize(TEXT + 15); });                                // endless text
    bad([](Part& p) { p.put(GROUPHEADER, 2); });                                    // malformed parts
    bad([](Part& p) { p.put(MARKERAT + 0x2C, 1); });
    SectionRecord record;
    CHECK(load(record, fixture()) && !convertLevel(record, 0) && !convertLevel(record, reinterpret_cast<uintptr_t>(&record)));
}

static std::string path(const char* directory, const char* name) { return std::string(directory) + name; }
static void writeFile(const std::string& name, const std::vector<char>& bytes) {
    FILE* f = std::fopen(name.c_str(), "wb");
    CHECK(f && std::fwrite(bytes.data(), 1, bytes.size(), f) == bytes.size() && !std::fclose(f));
}

// The unit of the fixture, whose third intro now belongs to a lens flare
static std::vector<Part> flareUnit() {
    auto parts = fixture();
    auto& crosses = parts[0].fixups[1];
    for (size_t i = 0; i < crosses.size(); i += 2)
        if (((crosses[i] | uint64_t(crosses[i + 1]) << 32) >> 14 & 0xFFFFFF) == (introAt(2) + 0x44) / 4) { // see Part::cross
            crosses.erase(crosses.begin() + i, crosses.begin() + i + 2);
            break;
        }
    parts[0].cross(introAt(2) + 0x44, 2, 0);
    Part flare{0, 62, std::vector<char>(0x16C + 0x48)};
    flare.put(4, 1);
    flare.local(8, 0x16C);
    flare.put(0x16C + 0x18, 77);
    parts.push_back(flare);
    return parts;
}

static void checkExtraData(Intro* intros) {
    void* raw = intros[2].extraData1;
    CHECK(raw && STREAM_GetIntroExtraData(&intros[2], 2) == raw && !STREAM_GetIntroExtraData(&intros[0], 0x5B)); // other families, no data
    auto* flare = static_cast<LensFlareAndCoronaExtraData*>(STREAM_GetIntroExtraData(&intros[2], 0x5B));
    CHECK(flare && (flare == raw) == !native && flare->numBillboards == 1 && flare->billboards[0].mode == 77);
    auto* deferred = STREAM_GetIntroExtraData(&intros[2], 0x50); // each family has its own layout
    CHECK(deferred && (deferred == flare) == !native);
    CHECK(STREAM_GetIntroExtraData(&intros[2], 0x5B) == flare); // converted once
    Intro stranger = intros[2]; // belongs to no unit
    CHECK(STREAM_GetIntroExtraData(&stranger, 0x5B) == (native ? nullptr : raw));
    // The player's data is too short
    if (native) for (int i = 0; i < 2; ++i) CHECK(!STREAM_GetIntroExtraData(&intros[1], 0x5B));
}

// Loads units from files through stream.cpp
static void checkStream() {
    std::snprintf(buildType, sizeof buildType, "icl%lu", GetCurrentProcessId());
    std::snprintf(pathPrefix, sizeof pathPrefix, "%s\\", buildType);
    CHECK(CreateDirectoryA(buildType, nullptr));
    playerInfo.numJensens = 2;
    playerInfo.jensens = jensens;

    const std::string names = "4\r\n1,box\r\n2,jensen\r\n3,lamp\r\n18,player\r\n";
    std::vector<char> units(4 + 3 * 132 + 6);
    drm::storeSlot(units.data(), 3);
    std::strcpy(units.data() + 4, "unit");
    std::strcpy(units.data() + 4 + 2 * 132, "last"); // the second name is unused
    units[4 + 3 * 132] = 1; // one object, then none
    writeFile(path(pathPrefix, "objectlist.txt"), {names.begin(), names.end()});
    writeFile(path(pathPrefix, "objlist.dat"), units);
    for (auto name : {"box", "jensen", "lamp", "player"}) {
        writeFile(path(pathPrefix, (std::string(name) + ".drm").c_str()), build({Part{0, uint32_t(name[0]), std::vector<char>(4)}}));
    }
    writeFile(path(pathPrefix, "unit.drm"), build(flareUnit()));
    auto broken = fixture();
    broken[0].id = 6;
    broken[0].put(ADMDAT + 0x14, 5000);
    if (native) writeFile(path(pathPrefix, "broken.drm"), build(broken));

    ensureObjectManager();
    STREAM_Init();
    CHECK(!std::strcmp(unitNameById(0), "unit") && !std::strcmp(unitNameById(2), "last") && !unitNameById(3));
    CHECK(!std::strcmp(objectName(1), "box") && !std::strcmp(objectName(3), "lamp") && objectIdByName("JENSEN") == 2);

    StreamUnit* unit = STREAM_LevelLoadAndInit("unit");
    CHECK(unit && unit == StreamTracker && unit->StreamUnitID == 33 && STREAM_GetStreamUnitWithID(33) == unit);
    auto* object = ResolveObject::find(path(pathPrefix, "unit.drm").c_str());
    CHECK(object && (is(unit->level, object->getRootWrapped()) == !native));
    // The player was replaced. The third marker entry is the first again, but created anyway, as before.
    CHECK((introduced == std::vector<std::string>{"100/1/33", "101/2/33", "102/3/33"}) && markersCreated == 3);
    auto* box = getByObjectListIndex(1);
    CHECK(box && box->resolveObject && box->resolveObject->m_ref == 1 && getByObjectListIndex(2) && getByObjectListIndex(3));
    Level* level = unit->level;
    Intro* intros = level->admdData->objects;
    CHECK(intros[0].field3C == 0x40 && intros[1].objectListIndex == 2 && !std::strcmp(level->unitData->name, "units\\box"));
    CHECK(STREAM_LevelLoadAndInit("unit") == unit && markersCreated == 3); // is there already

    checkExtraData(intros);

    STREAM_DumpAllLevels(0, false);
    CHECK(unit->used == 4 && intros[0].field3C == 0 && !box->resolveObject);
    STREAM_FreeResources();
    CHECK(!unit->used && !unit->level);

    // Unloading a unit does not release its resource yet, so the same level comes back.
    CHECK(STREAM_LevelLoadAndInit("unit") == unit && unit->level == level && level->admdData->objects == intros);
    CHECK(intros[1].objectListIndex == 2);
    checkExtraData(intros);

    for (auto name : {"broken", "missing"}) {
        if (!native && *name == 'b') continue; // x86 does not check
        for (int i = 0; i < 2; ++i) {
            introduced.clear();
            CHECK(!STREAM_LevelLoadAndInit(name) && !StreamTracker[1].used && introduced.empty() && !STREAM_GetStreamUnitWithName(name));
        }
    }
    CHECK(object->Release() == 1 && DTPDataSection::getPointer(5)); // the first load still has its reference
    CHECK(object->Release() == 0 && !DTPDataSection::getPointer(5));
    unit->used = 0;
    if (native) CHECK(ResolveObject::find(path(pathPrefix, "broken.drm").c_str())->Release() == 1);

    for (auto name : {"objectlist.txt", "objlist.dat", "box.drm", "jensen.drm", "lamp.drm", "player.drm", "unit.drm"})
        CHECK(DeleteFileA(path(pathPrefix, name).c_str()));
    if (native) CHECK(DeleteFileA(path(pathPrefix, "broken.drm").c_str()));
    CHECK(RemoveDirectoryA(buildType));
}

int main() {
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    checkLayout();
    checkStream();
    std::printf("%zu-bit level conversion passed, %d malformed levels\n", sizeof(void*) * 8, malformed);
}
