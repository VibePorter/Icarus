#include "scripts.h"
#include "cdcScript/ByteCodeEnum.h"
#include "cdcFile/FileHelpers.h"
#include "cdcFile/HackFileSystem.h"
#include "cdcGameShell/cdcGameShell.h"
#include "cdcNative/game/NsUnit.h"
#include "cdcObjects/ObjectManager.h"
#include "cdcResource/DTPDataSection.h"
#include "cdcResource/Resolve.h"
#include "cdcResource/ResolveObject.h"
#include "cdcScript/GarbageCollector.h"
#include "cdcScript/NativeScriptType.h"
#include "cdcScript/ScriptManager.h"
#include "cdcSound/sfxmarker.h"
#include "cdcWorld/Instance.h"
#include "cdcWorld/InstanceManager.h"
#include "cdcWorld/IntroExtraDataConvert.h"
#include "cdcWorld/LevelConvert.h"
#include "cdcWorld/Scenario.h"
#include "cdcWorld/SceneLayer.h"
#include "cdcNative/game/NsScenario.h"
#include "cdcScript/ScriptStorage.h"
#include "game/dtp/objecttypes/globalplayerinfo.h"
#include "game/script/game/NsScenario.h"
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
    const StreamUnit* at = STREAM_GetStreamUnitWithID(unit);
    CHECK(at->coreUnit || !at->scriptObject.Get()); // that of a level starts when all instances are there
    introduced.push_back(std::to_string(intro->uniqueID) + "/" + std::to_string(intro->objectListIndex) + "/" + std::to_string(unit));
    return nullptr;
}
void Instance::ReallyRemoveInstance() {}

static std::string unitEvents; // what the sequencer is told
void SEQUENCER_UnitLoaded(const StreamUnit& unit) { unitEvents += "+" + std::to_string(unit.StreamUnitID); }
void SEQUENCER_UnitDumped(const StreamUnit& unit) { CHECK(unit.used == 1 && unit.level); unitEvents += "-" + std::to_string(unit.StreamUnitID); }
static StreamingCallback* streaming;
void SceneLayer::AddStreamingCallback(StreamingCallback* callback) { streaming = callback; }
void SceneLayer::PreStreamIn(StreamUnit*) {}
void SceneLayer::PostStreamIn(StreamUnit* unit) { streaming->UnitLoaded(unit); }
void SceneLayer::StreamOut(StreamUnit* unit) { streaming->UnitDumped(unit); }

namespace cdc {
static HackFileSystem disk;
static GenericSection generic, collisionMeshes;
static DTPDataSection dtpHandler;
static ScriptSection scriptHandler;
ResolveSection* g_resolveSections[16] = {&generic, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, &dtpHandler, &scriptHandler,
                                         nullptr, nullptr, nullptr, nullptr, &collisionMeshes};
FileSystem* getDefaultFileSystem() { return &disk; }
void GameShell::LOAD_UnitFileName(char* name, const char* unit) { std::sprintf(name, "%s%s.drm", pathPrefix, unit); }
void GameShell::LOAD_ObjectFileName(char* name, const char* object) { std::sprintf(name, "%s%s.drm", pathPrefix, object); }
int32_t Resolve::Release(ResolveObject*& object) {
    if (object && object->Release() == 0) object = nullptr;
    return 0;
}
void SFXMARKER_Create(dtp::sfxmarker*) { ++markersCreated; }
void SFXMARKER_Destroy(dtp::sfxmarker*) {}
char* FSHelper_ReadFile(const char* path) {
    FILE* f = std::fopen(path, "rb");
    if (!f) return nullptr; // optional name list
    auto* bytes = new char[4096]{};
    std::fread(bytes, 1, 4095, f);
    std::fclose(f);
    return bytes;
}
}

constexpr uint32_t LEVEL = 0, MESHDATA = 0x60, INTROS = 0x110, IMFS = 0x260, OVERRIDES = 0x380, FIXEDAT = 0x390, UNIT = 0x3D0,
                   POST = 0x528, SEQUENCERS = 0x684, ACTIVE = 0x6A8, LINKS = 0x700, INDICES = 0x720, TERRAINAT = 0x740, PORTAL = 0x770, GROUP = 0x870,
                   GROUPHEADER = 0x890, STREAMS = 0x8AC, CELLS = 0x8C0, CELL = 0x8C4, CELLHEADER = 0x8EC, MARKERS = 0x950,
                   MARKERAT = 0x960, EXTRA = 0x9A0, TEXT = 0x9D0, MESHES = 0x9F0, VERTICES = 0xA80, FACES = 0xAB0, NODES = 0xAD0,
                   ADMDAT = 0xB30, MESHINSTANCES = 0xC44, MESHEND = 0xD40, NAMES = 0x9E0, BYTES = 0xD60;
constexpr uint32_t THING = 61, OTHERGROUP = 0x10, THINGBYTES = 0x24;
constexpr uint32_t introAt(uint32_t i) { return INTROS + i * 0x70; }
constexpr uint32_t imfAt(uint32_t i) { return IMFS + i * 0x90; }
constexpr uint32_t lists[] = {0x10, 0x28, 0x30, 0x38, 0x40, 0x48}; // of the active set

static void zero(Part& p, uint32_t begin, uint32_t end) { for (; begin < end; begin += 4) p.put(begin, 0); }

// Words without a meaning have a value that tells where they are.
static std::vector<Part> fixture() {
    Part p{7, 5, std::vector<char>(BYTES)}, x{0, THING, std::vector<char>(THINGBYTES)};
    for (uint32_t at = 0; at < GROUP; at += 4) p.put(at, 0xA0000000 | at);
    for (uint32_t at = MESHES; at < BYTES; at += 4) p.put(at, 0xA0000000 | at);
    p.local(LEVEL, TERRAINAT);
    p.local(LEVEL + 0x08, TEXT); // unknown, but a pointer
    p.put(LEVEL + 0x18, 33);
    p.local(LEVEL + 0x20, MESHDATA), p.local(LEVEL + 0x24, UNIT); // only where the navigation mesh is
    zero(p, LEVEL + 0x28, LEVEL + 0x2C); // no sound rooms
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
    zero(p, ADMDAT + 0x24, ADMDAT + 0x2C); // no markups, see markups()
    zero(p, ADMDAT + 0x6C, ADMDAT + 0x74); // no routes, see waypoints()
    zero(p, ADMDAT + 0x108, ADMDAT + 0x110); // no cover points, see coverPoints()
    p.put(ADMDAT + 0xA4, 2);
    p.local(ADMDAT + 0xA8, IMFS);

    const uint32_t objects[] = {1, 0x12, 3};
    for (uint32_t i = 0; i < 3; ++i) {
        const uint32_t at = introAt(i);
        p.put(at + 0x30, 0xBBBB0000 | objects[i]);
        p.put(at + 0x38, 100 + i);
        p.put(at + 0x3C, 0);
        p.put(at + 0x40, 0xBBBB00BB);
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
    p.put(UNIT + 0x6C, 2);
    p.local(UNIT + 0x78, NAMES);
    p.local(NAMES, TEXT);
    p.local(NAMES + 4, TEXT + 6);
    p.local(POST + 0x11C, ACTIVE);
    zero(p, POST + 0x134, POST + 0x144); // no lights, see lightGroups()
    p.put(POST + 0x154, 2);
    p.local(POST + 0x158, SEQUENCERS);
    p.put(SEQUENCERS + 8, 0xFFFFFF01), p.put(SEQUENCERS + 20, 0xFFFFFF00);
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
    p.put(TERRAINAT + 0x14, 2);
    p.local(TERRAINAT + 0x18, MESHINSTANCES);
    p.put(TERRAINAT + 0x1C, 2);
    p.local(TERRAINAT + 0x20, MESHES);
    p.local(MESHES + 0x20, VERTICES);
    p.local(MESHES + 0x24, FACES);
    p.local(MESHES + 0x28, NODES);
    p.put(MESHES + 0x2C, 3);
    p.put(MESHES + 0x30, 2);
    p.put(MESHES + 0x34, 4);
    p.put(MESHES + 0x40, 2 << 16 | 1);
    zero(p, MESHES + 0x44 + 0x20, MESHES + 0x44 + 0x44); // an empty one
    p.local(MESHINSTANCES + 0x74, MESHES);
    p.local(MESHINSTANCES + 0x80 + 0x74, MESHES + 0x44);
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
    CHECK(!level.navMesh || (is(level.navMesh, bytes + MESHDATA) && is(level.navMeshEnd, bytes + UNIT)));
    CHECK(!level.soundRooms);
    SAME(level, dword34, 0x34);
    SAME(level, origin, 0x40);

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
    SAME(admd, unknownB0, ADMDAT + 0xB0);
    CHECK(!admd.numCoverPoints && !admd.coverPoints);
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
        SAME(intro, stridx_name, at + 0x4C);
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
    CHECK(unit.numCinematics == 2 && !std::strcmp(unit.cinematics[0], "first") && !std::strcmp(unit.cinematics[1], "units\\box"));
    SAME(unit, dword68, UNIT + 0x68);
    SAME(unit, dword74, UNIT + 0x74);
    SAME(unit, dword7C, UNIT + 0x7C);
    SAME(unit, m_scriptTypeID, UNIT + 0x60);
    SAME(unit, dword140, UNIT + 0x140);
    SAME(unit, dword148, UNIT + 0x148);
    SAME(unit, startIntro, UNIT + 0x150);
    PostProcessing& post = *unit.postprocessing;
    SAME(post, gap0, POST);
    SAME(post, ssaoMaterial_A, POST + 0x14);
    SAME(post, ssaoMaterials_inUse, POST + 0x20);
    SAME(post, globalParamInit, POST + 0x24);
    SAME(post, gap110, POST + 0x110);
    SAME(post, dword120, POST + 0x120);
    SAME(post, dword12C, POST + 0x12C);
    SAME(post, dword130, POST + 0x130);
    SAME(post, unknown144, POST + 0x144);
    CHECK(!post.numLightGroups && !post.numLightAnimations);
    CHECK(post.numSequencers == 2);
    for (uint32_t i = 0; i < 2; ++i) {
        SAME(post.sequencers[i], graph, SEQUENCERS + i * 12);
        SAME(post.sequencers[i], variable, SEQUENCERS + i * 12 + 4);
        CHECK(post.sequencers[i].wanted == !i);
    }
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
    SAME(terrain, countWaterSurfaces, TERRAINAT + 8);
    CHECK(terrain.numMeshInstances == 2 && terrain.numMeshes == 2);
    CollisionMesh& mesh = terrain.meshes[0];
    SAME(mesh, min, MESHES);
    SAME(mesh, max, MESHES + 0x10);
    SAME(mesh, dword38, MESHES + 0x38);
    CHECK(is(mesh.vertices, bytes + VERTICES) && is(mesh.faces, bytes + FACES) && is(mesh.nodes, bytes + NODES));
    CHECK(mesh.numNodes == 3 && mesh.numFaces == 2 && mesh.numVertices == 4 && mesh.vertexFormat == 1 && mesh.depth == 2);
    CHECK(!terrain.meshes[1].numNodes && !terrain.meshes[1].vertices && !terrain.meshes[1].faces && !terrain.meshes[1].nodes);
    for (uint32_t i = 0; i < 2; ++i) {
        CollisionMeshInstance& instance = terrain.meshInstances[i];
        const uint32_t at = MESHINSTANCES + i * 0x80;
        SAME(instance, matrix, at);
        SAME(instance, position, at + 0x40);
        SAME(instance, min, at + 0x50);
        SAME(instance, max, at + 0x60);
        SAME(instance, flags, at + 0x78);
        CHECK(instance.mesh == &terrain.meshes[i]);
    }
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

// The way levels are shipped: what a mesh points to is in a section of its own
static void checkCollisionSection() {
    for (int kind = 0; kind < 5; ++kind) {
        auto parts = fixture();
        const uint32_t sites[] = {MESHES + 0x20, MESHES + 0x24, MESHES + 0x28}, offsets[] = {0, 48, 48 + 24};
        for (int i = 0; i < 3; ++i) unlink(parts[0], sites[i]), parts[0].cross(sites[i], 2, offsets[i] + (kind == 1) * 4);
        parts.push_back({13, 77, std::vector<char>(48 + 24 + 3 * 28)});
        if (kind == 2) parts[2].bytes.resize(48 + 24 + 2 * 28); // a node is missing
        if (kind == 3) parts[2].type = 14; // not loaded
        if (kind == 4) parts[0].put(MESHES + 0x30, 0x7FFFFFFF);
        SectionRecord record;
        CHECK(load(record, parts));
        const auto level = convertLevel(record, reinterpret_cast<uintptr_t>(record.get(0)->base()));
        CHECK(!!level == !kind);
        if (kind) continue;
        const char* data = static_cast<const char*>(record.get(2)->base());
        const CollisionMesh& mesh = level->level.terrain->meshes[0];
        CHECK(is(mesh.vertices, data) && is(mesh.faces, data + offsets[1]) && is(mesh.nodes, data + offsets[2]));
    }
}

// The routes of people. What is malformed there leaves the rest of the level as it is
static void waypoints() {
    using Node = dtp::WaypointNode;
    constexpr uint32_t SETS = BYTES, NODES = SETS + 2 * 0x60, DATA = NODES + 7 * 0x50, POINT = DATA + 0x40, LIST = POINT + 0x40, ENTRIES = LIST + 0x18, PERSON = ENTRIES + 2 * 0x38, START = PERSON + 0x84, ALL = START + 8;
    auto real = [](float f) { uint32_t word; std::memcpy(&word, &f, 4); return word; };
    auto routes = [&](Part& p) {
        p.bytes.resize(ALL);
        p.put(ADMDAT + 0x6C, 2), p.local(ADMDAT + 0x70, SETS);
        for (uint32_t i = 0; i < 4; ++i) p.put(SETS + 0x60 + i * 20, real(1));
        p.put(SETS + 0x60 + 0x30, real(1000));
        p.put(SETS + 0x60 + 0x50, 7), p.local(SETS + 0x60 + 0x54, NODES), p.put(SETS + 0x60 + 0x58, 2);
        const uint8_t kinds[] = {Node::Pass, Node::Wait, Node::LookAt, Node::LookForever, Node::Here, Node::AtAnchor, Node::WaitForever};
        const uint32_t data[] = {0, DATA, DATA + 0x10, DATA + 0x10, LIST + 8, LIST, 0};
        for (uint32_t i = 0; i < 7; ++i) {
            const uint32_t at = NODES + i * 0x50;
            p.put(at + 0x10, real(1)), p.put(at + 0x30, real(i * 10.f)), p.bytes[at + 0x41] = char(kinds[i]), p.put(at + 0x4C, i);
            if (data[i]) p.local(at + 0x44, data[i]);
        }
        p.put(NODES + 0x44, 0xBADBAD); // not used by this kind
        p.put(DATA, 50), p.put(DATA + 4, real(2)), p.put(DATA + 8, real(3));
        p.put(DATA + 0x10, 60), p.local(DATA + 0x14, POINT), p.put(DATA + 0x18, real(4)), p.put(DATA + 0x1C, real(5));
        p.put(POINT + 0x34, real(77));
        p.put(LIST, 0x50B8), p.put(LIST + 4, 3), p.put(LIST + 8, 70), p.put(LIST + 0xC, 1), p.put(LIST + 0x10, 2), p.local(LIST + 0x14, ENTRIES);
        p.put(ENTRIES + 0x38, 0x365), p.put(ENTRIES + 0x3C, 30);
        p.put(PERSON, dtp::IntroDataNpc::kType), p.local(PERSON + 0x58, START), p.local(START, SETS + 0x60), p.put(START + 4, 4);
    };
    auto change = [&](const std::function<void(Part&)>& more, bool good) {
        edit(true, [&](Part& p) { routes(p), more(p); }, [&](Level& level, const char*, const char*) {
            CHECK(level.admdData->numWaypointSets == (good ? 2 : 0) && level.terrain);
        });
    };
    { // a section that is still loaded would be shared with the next one
        auto parts = fixture();
        routes(parts[0]);
        SectionRecord record;
        CHECK(load(record, parts));
        const auto base = reinterpret_cast<uintptr_t>(record.get(0)->base());
        const auto level = convertLevel(record, base);
        CHECK(level);
        const ADMD& admd = *level->level.admdData;
        CHECK(admd.numWaypointSets == 2 && !admd.waypointSets[0].numNodes);
        const auto& set = admd.waypointSets[1];
        CHECK(set.numNodes == 7 && set.mode == dtp::WaypointSet::BackAndForth && set.matrix[3][0] == 1000);
        const Node* n = set.nodes;
        CHECK(n[0].kind == Node::Pass && !n[0].data && n[0].axes[1][0] == 1 && n[3].position[0] == 30 && n[3].movement == 3);
        CHECK(n[1].wait->percent == 50 && n[1].wait->min == 2 && n[1].wait->max == 3);
        CHECK(n[2].look->percent == 60 && n[2].look->max == 5 && n[2].look->point->position[1] == 77);
        CHECK(n[3].look->point->position[1] == 77 && !n[3].look->max);
        CHECK(n[4].here->percent == 70 && n[4].here->count == 2 && n[4].here->entries[1].graph == 0x365 && n[4].here->entries[1].weight == 30);
        CHECK(n[5].atAnchor->anchor == 0x50B8 && n[5].atAnchor->section == 3 && n[5].atAnchor->list.stays == 1);
        // A person who walks one of them from the start
        auto* person = static_cast<dtp::IntroDataNpc*>(level->convertIntroExtra(record, base + PERSON, 0x53));
        CHECK(person && person->start == dtp::IntroDataNpc::Walks && person->route->set == &set && person->route->node == 4);
    }
    for (uint32_t to : {SETS + 0x30, NODES, SETS + 2 * 0x60}) { // none
        auto other = fixture();
        routes(other[0]), move(other[0], START, to);
        SectionRecord record;
        CHECK(load(record, other));
        const auto base = reinterpret_cast<uintptr_t>(record.get(0)->base());
        const auto level = convertLevel(record, base);
        CHECK(level);
        auto* person = static_cast<dtp::IntroDataNpc*>(level->convertIntroExtra(record, base + PERSON, 0x53));
        CHECK(person && !person->route->set);
    }
    change([](Part&) {}, true);
    change([](Part& p) { unlink(p, NODES + 0x50 + 0x44); }, true); // they pass through
    change([](Part& p) { p.bytes[NODES + 0x50 + 0x41] = 99; }, true);
    change([](Part& p) { unlink(p, DATA + 0x14); }, true);
    for (uint32_t site : {ADMDAT + 0x70, SETS + 0x60 + 0x54, LIST + 0x14}) change([=](Part& p) { unlink(p, site); }, false);
    for (uint32_t site : {ADMDAT + 0x6C, SETS + 0x60 + 0x50, LIST + 0x10})
        for (uint32_t count : {500u, 0x20000001u, UINT32_MAX}) change([=](Part& p) { p.put(site, count); }, false);
    for (uint32_t site : {ADMDAT + 0x70, SETS + 0x60 + 0x54, NODES + 0x50 + 0x44, DATA + 0x14, LIST + 0x14, NODES + 5 * 0x50 + 0x44}) {
        change([=](Part& p) { stray(p, site, TEXT); }, false);
        change([=](Part& p) { move(p, site, ALL - 4); }, false);
    }
}

// Groups of lights that scripts change together
static void lightGroups() {
    constexpr uint32_t GROUPS = BYTES, LIGHTS = GROUPS + 0x20, PARTS = LIGHTS + 0xC, ANIMATIONS = PARTS + 8, ALL = ANIMATIONS + 0x60;
    auto fill = [&](Part& p) {
        p.bytes.resize(ALL);
        p.put(POST + 0x134, 2), p.local(POST + 0x138, GROUPS);
        p.put(POST + 0x13C, 2), p.local(POST + 0x140, ANIMATIONS);
        p.put(GROUPS + 0x10, 3), p.local(GROUPS + 0x14, LIGHTS);
        p.put(GROUPS + 0x18, 1), p.local(GROUPS + 0x1C, PARTS);
        for (uint32_t i = 0; i < 3; i++) p.put(LIGHTS + i * 4, 500 + i);
        p.put(PARTS, 600), p.put(ANIMATIONS + 0x30 + 0x28, 0x4917);
    };
    auto change = [&](const std::function<void(Part&)>& more, bool good) {
        edit(true, [&](Part& p) { fill(p), more(p); }, [&](Level& level, const char* bytes, const char*) {
            const PostProcessing& post = *level.unitData->postprocessing;
            CHECK(post.numSequencers == 2 && post.numLightGroups == (good ? 2 : 0) && post.numLightAnimations == (good ? 2 : 0));
            if (!good) return;
            CHECK(!post.lightGroups[0].numLights && !post.lightGroups[0].lights);
            CHECK(post.lightGroups[1].numLights == 3 && post.lightGroups[1].lights[2] == 502 && post.lightGroups[1].numParts == 1);
            CHECK(is(post.lightGroups[1].parts, bytes + PARTS) && post.lightAnimations[1].colors == 0x4917);
        });
    };
    change([](Part&) {}, true);
    for (uint32_t site : {POST + 0x138, POST + 0x140, GROUPS + 0x14, GROUPS + 0x1C}) {
        change([=](Part& p) { unlink(p, site); }, false);
        change([=](Part& p) { move(p, site, ALL - 4); }, false);
    }
    for (uint32_t site : {POST + 0x134, POST + 0x13C, GROUPS + 0x10, GROUPS + 0x18})
        for (uint32_t count : {500u, 0x20000001u, UINT32_MAX}) change([=](Part& p) { p.put(site, count); }, false);
}

// Lines for cover
static void markups() {
    constexpr uint32_t LIST = BYTES, LINES = LIST + 8, POINTS = LINES + 2 * 0x54, ALL = POINTS + 3 * 0x18;
    auto real = [](float f) { uint32_t word; std::memcpy(&word, &f, 4); return word; };
    auto fill = [&](Part& p) {
        p.bytes.resize(ALL);
        p.put(ADMDAT + 0x24, 2), p.local(ADMDAT + 0x28, LIST);
        p.local(LIST, LINES + 0x54), p.local(LIST + 4, LINES); // not in the order of the list
        p.put(LINES + 0x44, 0x00070009), p.put(LINES + 0x48, 9);
        p.put(LINES + 0x54 + 0x30, real(50)), p.put(LINES + 0x54 + 0x48, dtp::Markup::Cover);
        p.put(LINES + 0x54 + 0x4C, 3), p.local(LINES + 0x54 + 0x50, POINTS);
        p.put(POINTS + 0x18 + 4, real(70)), p.put(POINTS + 0x18 + 0x14, real(1));
    };
    auto change = [&](const std::function<void(Part&)>& more, bool good) {
        edit(true, [&](Part& p) { fill(p), more(p); }, [&](Level& level, const char* bytes, const char*) {
            const ADMD& admd = *level.admdData;
            CHECK(admd.numMarkups == (good ? 2 : 0) && !admd.markups == !good && level.terrain);
            CHECK(admd.numObjects == 3);
            if (!good) return;
            const dtp::Markup& line = *admd.markups[0];
            CHECK(line.kind == dtp::Markup::Cover && line.numPoints == 3 && line.matrix[3][0] == 50 && is(line.points, bytes + POINTS));
            CHECK(line.points[1].position[1] == 70 && line.points[1].direction[2] == 1);
            CHECK(admd.markups[1]->id == 9 && admd.markups[1]->unknown46 == 7 && admd.markups[1]->kind == 9 && !admd.markups[1]->points);
        });
    };
    change([](Part&) {}, true);
    for (uint32_t site : {ADMDAT + 0x28, LIST, LIST + 4, LINES + 0x54 + 0x50}) {
        change([=](Part& p) { unlink(p, site); }, false);
        change([=](Part& p) { move(p, site, ALL - 4); }, false);
        change([=](Part& p) { stray(p, site, TEXT); }, false);
    }
    for (uint32_t site : {ADMDAT + 0x24, LINES + 0x54 + 0x4C})
        for (uint32_t count : {500u, 0x20000001u, UINT32_MAX}) change([=](Part& p) { p.put(site, count); }, false);
}

// Where people take cover
static void coverPoints() {
    constexpr uint32_t POINTS = BYTES, ALL = POINTS + 3 * 0x70;
    auto change = [&](const std::function<void(Part&)>& more, bool good) {
        edit(true, [&](Part& p) {
            p.bytes.resize(ALL);
            p.put(ADMDAT + 0x108, 3), p.local(ADMDAT + 0x10C, POINTS);
            p.put(POINTS + 0x70 + 0x10, 0x3F800000), p.put(POINTS + 0x70 + 0x24, 0xBF800000), p.put(POINTS + 0x70 + 0x48, 0x40A00000), p.put(POINTS + 0x70 + 0x50, 0x25);
            more(p);
        }, [&](Level& level, const char* bytes, const char*) {
            const ADMD& admd = *level.admdData;
            CHECK(admd.numCoverPoints == (good ? 3 : 0) && !admd.coverPoints == !good && level.terrain && admd.numObjects == 3);
            if (!good) return;
            const dtp::CoverPoint& point = admd.coverPoints[1];
            CHECK(is(admd.coverPoints, bytes + POINTS) && point.right[0] == 1 && point.facing[1] == -1 && point.position[2] == 5);
            CHECK(point.flags == (dtp::CoverPoint::Left | dtp::CoverPoint::Over | dtp::CoverPoint::Usable) && !point.state);
        });
    };
    change([](Part&) {}, true);
    change([](Part& p) { unlink(p, ADMDAT + 0x10C); }, false);
    change([](Part& p) { move(p, ADMDAT + 0x10C, ALL - 4); }, false);
    for (uint32_t count : {4u, 500u, 0x20000001u, UINT32_MAX}) change([=](Part& p) { p.put(ADMDAT + 0x108, count); }, false);
}

static void checkLayout() {
    coverPoints();
    markups();
    lightGroups();
    waypoints();
    checkCollisionSection();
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
    auto noMesh = [](Level& level, const char*, const char*) { CHECK(!native || (!level.navMesh && !level.navMeshEnd)); };
    edit(true, [](Part& p) { unlink(p, LEVEL + 0x20), unlink(p, LEVEL + 0x24); }, noMesh);
    edit(true, [](Part& p) { unlink(p, LEVEL + 0x24); }, noMesh);
    edit(true, [](Part& p) { unlink(p, LEVEL + 0x24), p.local(LEVEL + 0x24, MESHDATA); }, noMesh);
    edit(true, [](Part&) {}, [](Level& level, const char*, const char*) { CHECK(level.navMesh); });
    edit(true, [](Part& p) { unlink(p, LEVEL + 0x50); }, [](Level& level, const char*, const char*) { // intros only
        CHECK(!level.pSceneData && !std::strcmp(level.admdData->objects[0].sceneCellIdent->name, "first"));
        CHECK(level.admdData->objects[1].sceneCellIdent->numCells == 9);
    });
    edit(true, [](Part& p) { p.put(UNIT + 0x6C, 0); }, [](Level& level, const char*, const char*) { CHECK(!level.unitData->numCinematics); });
#ifdef ICARUS_NATIVE_RESOURCES // names that are malformed are left out
    edit(true, [](Part& p) { p.put(UNIT + 0x6C, 100000); }, [](Level& level, const char*, const char*) { CHECK(!level.unitData->numCinematics && !level.unitData->cinematics); });
#endif
    edit(true, [](Part& p) { unlink(p, UNIT + 0x144); }, [](Level& level, const char*, const char*) { CHECK(!level.unitData->postprocessing); });
    edit(true, [](Part& p) { unlink(p, POST + 0x158); p.put(POST + 0x154, 0); }, [](Level& level, const char*, const char*) { CHECK(!level.unitData->postprocessing->sequencers); });
    edit(true, [](Part& p) { unlink(p, POST + 0x11C); }, [](Level& level, const char*, const char*) { CHECK(!level.unitData->postprocessing->ppactiveset); });
    edit(true, [](Part& p) { unlink(p, introAt(1) + 0x44); });                      // the engine skips it
    edit(true, [](Part& p) { p.put(EXTRA, 0x40C); move(p, introAt(1) + 0x44, BYTES - 4); p.put(BYTES - 4, 0x40C); });
    edit(true, [](Part& p) { for (uint32_t site : {0x18, 0x20}) unlink(p, TERRAINAT + site); }, [](Level& level, const char*, const char*) {
        CHECK(!level.terrain->numMeshes && !level.terrain->numMeshInstances && !level.terrain->meshes && !level.terrain->meshInstances);
    });
    edit(true, [](Part& p) { unlink(p, MESHINSTANCES + 0x74); }, [](Level& level, const char*, const char*) { CHECK(!level.terrain->meshInstances[0].mesh); });
    edit(true, [](Part& p) { p.put(MESHES + 0x40, 0); p.put(MESHES + 0x34, 8); });  // half as large
    edit(true, [](Part& p) { p.put(TERRAINAT, 0); unlink(p, TERRAINAT + 4); }, [](Level& level, const char*, const char*) { CHECK(!level.terrain->signalConnections); });

    auto bad = [](const std::function<void(Part&)>& change) { edit(false, change); };
    for (uint32_t site : {LEVEL, LEVEL + 0x2C, LEVEL + 0x30, LEVEL + 0x50, ADMDAT + 0x18, ADMDAT + 0x5C, ADMDAT + 0xA8, MARKERS,
                          introAt(1) + 0x44, introAt(0) + 0x5C, imfAt(0) + 0x40, imfAt(0) + 0x44, imfAt(0) + 0x4C, imfAt(0) + 0x74,
                          UNIT, UNIT + 0x144, POST + 0x11C, POST + 0x158, ACTIVE, ACTIVE + 0xC, ACTIVE + 0x14, ACTIVE + 0x4C, TERRAINAT + 4,
                          TERRAINAT + 0x18, TERRAINAT + 0x20, MESHES + 0x20, MESHES + 0x24, MESHES + 0x28, MESHINSTANCES + 0x74})
        bad([=](Part& p) { stray(p, site, TEXT); });                                // offset without a relocation
    for (uint32_t site : {LEVEL, LEVEL + 0x2C, LEVEL + 0x30, LEVEL + 0x50, ADMDAT + 0x18, ADMDAT + 0x5C, ADMDAT + 0xA8, MARKERS,
                          introAt(1) + 0x44, introAt(0) + 0x5C, imfAt(0) + 0x40, imfAt(0) + 0x74, UNIT + 0x144, POST + 0x11C, POST + 0x158, ACTIVE + 0xC,
                          ACTIVE + 0x4C, TERRAINAT + 4, TERRAINAT + 0x18, TERRAINAT + 0x20, MESHES + 0x20, MESHES + 0x24, MESHES + 0x28}) {
        bad([=](Part& p) { move(p, site, BYTES - 8); if (site == introAt(1) + 0x44) p.put(BYTES - 8, 0x40B); }); // leaves the section
        if (site != introAt(1) + 0x44) bad([=](Part& p) { move(p, site, BYTES - 0x200 + 2); }); // unaligned
    }
    for (uint32_t site : {LEVEL + 0x30, ADMDAT + 0x18, ADMDAT + 0x5C, ADMDAT + 0xA8, MARKERS, imfAt(0) + 0x74, ACTIVE + 0xC, ACTIVE + 0x4C,
                          TERRAINAT + 4})
        bad([=](Part& p) { unlink(p, site); });                                     // required
    for (uint32_t site : {ADMDAT + 0x14, ADMDAT + 0x58, ADMDAT + 0xA4, imfAt(0) + 0x70, POST + 0x154, ACTIVE + 8}) {
        bad([=](Part& p) { p.put(site, 5000); });
        bad([=](Part& p) { p.put(site, UINT32_MAX); });
    }
    for (uint32_t offset : lists) bad([=](Part& p) { p.put(ACTIVE + offset, 5000); });
    bad([](Part& p) { p.put(TERRAINAT, 9 << 16); });
    bad([](Part& p) { p.put(ADMDAT + 0x14, 0); stray(p, ADMDAT + 0x18, INTROS); }); // even if it is empty
    for (uint32_t site : {TERRAINAT + 0x14, TERRAINAT + 0x1C, MESHES + 0x2C, MESHES + 0x30, MESHES + 0x34}) {
        bad([=](Part& p) { p.put(site, 500); });
        bad([=](Part& p) { p.put(site, UINT32_MAX); });
        bad([=](Part& p) { p.put(site, 0x20000001); });
    }
    for (uint32_t offset : {TEXT, MESHES + 4, MESHES + 0x88}) bad([=](Part& p) { move(p, MESHINSTANCES + 0x74, offset); }); // no mesh
    edit(true, [](Part& p) { p.bytes.resize(MESHEND); });                           // without some padding
    bad([](Part& p) { p.bytes.resize(MESHEND - 4); });
    bad([](Part& p) { move(p, UNIT, BYTES - 1); p.bytes[BYTES - 1] = 1; });                                // endless text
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
// The script of the unit
constexpr uint32_t UNITSCRIPT = 900;
struct UnitType final : NativeScriptType {
    UnitType() : NativeScriptType("game", "unit") {}
    ScriptObject* CreateObject(ScriptType* type) override { return new NsUnit(type); }
};
static Part unitScript(const char* name) {
    Builder script(UNITSCRIPT, 0);
    script.part.put(0x1C, 8); // size of the members
    script.part.local(0x0C, script.text("game"));
    script.part.local(0x10, script.text(name));
    // Its state sleeps twice
    const auto prototype = script.prototype(0);
    script.part.local(0x34, prototype);
    const auto functions = script.functions(1);
    script.part.local(functions, prototype);
    script.part.local(functions + 0x18, script.array(3, {uint32_t(SCMD_SLEEP) << 24, uint32_t(SCMD_SLEEP) << 24, uint32_t(SCMD_RET) << 24}));
    const auto states = script.add({0});
    script.part.local(states, functions);
    script.part.put(0x3C, 1 << 16);
    script.part.local(0x40, states);
    return script.part;
}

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
    parts[0].put(UNIT + 0x60, UNITSCRIPT);
    parts.push_back(unitScript("unit"));
    return parts;
}

static void checkExtraData(Intro* intros) {
    void* raw = intros[2].extraData1;
    CHECK(raw && STREAM_GetIntroExtraData(&intros[2], 1) == raw && !STREAM_GetIntroExtraData(&intros[0], 0x5B)); // other families, no data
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

// Scripts derived from the native types of scenarios, whose functions can be called from here
constexpr uint32_t SCENARIOSCRIPT = 910, MANAGERSCRIPT = 911, SCENARIOS = 501, PLACE = 33, OTHERPLACE = 34;
static uint32_t events[2];
static void onEvent5(void*, int32_t numArgs, DataValue*, void*) { CHECK(!numArgs); ++events[0]; }
static void onEvent6(void*, int32_t numArgs, DataValue*, void*) { CHECK(!numArgs); ++events[1]; }

static Part nativeScript(uint32_t id, const char* name, const std::vector<bool>& takesBool) {
    Builder script(id, 0);
    const auto count = uint32_t(takesBool.size());
    script.part.put(0x1C, 8);
    script.part.local(0x0C, script.text("game/script/game/game"));
    script.part.local(0x10, script.text(name));
    std::vector<uint32_t> prototypes;
    for (uint32_t i = 0; i < count; ++i) {
        const auto at = script.add({0, i << 16, 0, 0, DataType::DTVOID, 0, 0});
        script.part.byId(at, SCRIPT, id);
        if (takesBool[i]) script.part.local(at + 0x0C, script.members({{DataType::BOOL, 0, 0}}));
        prototypes.push_back(at);
    }
    const auto functions = script.array(count, std::vector<uint32_t>(count * 7));
    script.part.local(0x38, functions);
    const auto tables = script.add(std::vector<uint32_t>(count));
    for (uint32_t i = 0; i < count; ++i) {
        script.part.local(functions + i * 0x1C, prototypes[i]);
        script.part.put(functions + i * 0x1C + 4, Function::NATIVE);
        const auto table = script.add({1, 0});
        script.part.local(table + 4, functions + i * 0x1C);
        script.part.local(tables + i * 4, table);
    }
    script.part.put(0x3C, count);
    script.part.local(0x44, tables);
    return script.part;
}

struct UnitOf { const char* name; uint32_t unit, parent; };
static Part scenario(uint32_t id, uint32_t script, const std::vector<UnitOf>& units, uint32_t count, uint32_t keeps = 0) {
    Part part{7, id, std::vector<char>(0x10 + units.size() * 0x28)};
    part.put(0, script);
    part.put(4, count);
    part.local(8, 0x10);
    part.put(0xC, keeps);
    for (uint32_t i = 0; i < units.size(); ++i) {
        const uint32_t text = 0x10 + uint32_t(units.size()) * 8 + i * 0x20;
        part.local(0x10 + i * 8, text);
        part.put(0x10 + i * 8 + 4, units[i].unit | units[i].parent << 16);
        std::strcpy(part.bytes.data() + text, units[i].name);
    }
    return part;
}

static void checkScenarios(ScriptManager& manager) {
    const auto databaseFile = path(pathPrefix, "scenario_database.drm");
    CHECK(!SCENARIO_LoadDatabase() && !SCENARIO_Find(SCENARIOS)); // no file
    writeFile(databaseFile, build({Part{0, 1, {4, 0, 0}}}));
    CHECK(!SCENARIO_LoadDatabase() && !ResolveObject::find(databaseFile.c_str()));

    RegisterScenarios(manager);
    Part root{0, 1, std::vector<char>(32)};
    root.put(0, 7);
    for (uint32_t i = 0; i < 7; ++i) root.put(4 + i * 4, i == 6 ? 999 : SCENARIOS + i); // the last does not exist
    writeFile(databaseFile, build({root, nativeScript(SCENARIOSCRIPT, "scenario", {false, false, true, false, false, false, false}),
        nativeScript(MANAGERSCRIPT, "scenariomanager", {true}),
        scenario(SCENARIOS, SCENARIOSCRIPT, {{"scna", 40, PLACE}, {"scnb", 41, OTHERPLACE}, {"gone", 42, PLACE}}, 3, 1),
        scenario(SCENARIOS + 1, SCENARIOSCRIPT, {}, 0),
        scenario(SCENARIOS + 2, SCENARIOSCRIPT, {{"scna", 40, PLACE}}, native ? 5000 : 1),
        scenario(SCENARIOS + 3, 920, {{"scna", 40, PLACE}}, 1), // no script
        scenario(SCENARIOS + 4, MANAGERSCRIPT, {{"scna", 40, PLACE}}, 1), // a script of another kind
        scenario(SCENARIOS + 5, SCENARIOSCRIPT, {{native ? "broken" : "gone", 43, PLACE}}, 1)}));
    for (auto [name, id] : {std::pair{"scna", 40u}, {"scnb", 41u}, {"place", PLACE}, {"next", OTHERPLACE}}) {
        auto unit = flareUnit();
        unit[0].id = 600 + id; // the first section with an id is used for all
        unit[0].put(LEVEL + 0x18, id);
        writeFile(path(pathPrefix, (std::string(name) + ".drm").c_str()), build(unit));
    }
    const auto collect = [] { GarbageCollector::s_instance->Collect(); return GarbageCollector::s_instance->NumObjects(); };
    const auto named = STREAM_GetStreamUnitWithName;

    for (int pass = 0; pass < 2; ++pass) {
        CHECK(SCENARIO_LoadDatabase() && SCENARIO_LoadDatabase());
        CHECK(SCENARIO_GetAll().size() == (native ? 3 : 4) && !SCENARIO_Find(SCENARIOS + 2) == native);
        CHECK(!SCENARIO_Find(SCENARIOS + 3) && !SCENARIO_Find(SCENARIOS + 4) && !SCENARIO_Find(999));
        ScriptType* type = scriptHandler.FindScript(SCENARIOSCRIPT);
        type->blob->m_functions[5].nativeFunc = onEvent5;
        type->blob->m_functions[6].nativeFunc = onEvent6;
        events[0] = events[1] = 0;
        // Found like scripts do it
        const auto get = [](uint32_t id) {
            GCObject* object = nullptr;
            ScenarioRefGet(&id, 0, nullptr, &object);
            GCPtr<NsScenario> script(static_cast<NsScenario*>(object));
            GCAssign<GCObject>(object, nullptr);
            return script;
        };
        const auto call = [](NsScenario* script, uint32_t function, bool argument = false) {
            DataValue argumentValue{};
            argumentValue.int8Value = argument;
            uint8_t result = 7;
            script->GetType()->blob->m_functions[function].nativeFunc(script, function == 2, &argumentValue, &result);
            return result;
        };
        GCPtr<NsScenario> script = get(SCENARIOS), empty = get(SCENARIOS + 1), broken = get(SCENARIOS + 5);
        CHECK(script && script->m_scenario == SCENARIO_Find(SCENARIOS) && empty && broken && !get(999).Get());

        // Without a level
        call(script, 2);
        CHECK(!events[1] && call(script, 4) == 0);
        call(empty, 1);
        CHECK(events[0] == 1 && call(empty, 4) == 1);
        SCENARIO_Update();

        introduced.clear();
        StreamUnit* place = STREAM_LevelLoadAndInit("place");
        CHECK(place && !place->scenarioId && !place->coreUnit && introduced.size() == 3 && !named("scna"));
        introduced.clear();

        call(script, 0); // preload
        StreamUnit* unit = named("scna");
        CHECK(unit && unit->hidden && unit->coreUnit == place && unit->scenarioId == SCENARIOS && !named("scnb") && !named("gone"));
        for (int i = 0; i < 2; ++i) SCENARIO_Update();
        CHECK(unit->level && unit->StreamUnitID == 40 && unit->hidden && introduced.empty());
        CHECK(unit->scriptObject.Get() && unit->scriptObject->m_unit == unit && call(script, 4) == 0);
        place->imfShowRange[1] = 1;
        call(script, 1);
        CHECK(events[0] == 2 && call(script, 4) == 1 && !unit->hidden);
        call(script, 1); // is active
        call(script, 0);
        for (int i = 0; i < 2; ++i) SCENARIO_Update();
        // The players are for levels
        CHECK(events[0] == 2 && (introduced == std::vector<std::string>{"100/1/40", "102/3/40"}) && unit->imfShowRange[1] == 2);

        // A level that comes later
        introduced.clear();
        CHECK(STREAM_LevelLoadAndInit("next") && named("scnb"));
        CHECK(introduced.size() == 3);
        SCENARIO_Update();
        CHECK(introduced.size() == 5 && introduced[3] == "100/1/41" && named("scnb")->coreUnit == named("next"));

        // The units go with their level and come back with it
        STREAM_DumpUnit(place, false);
        CHECK(place->used == 4 && unit->used == 4 && !unit->scriptObject.Get() && named("scnb"));
        STREAM_FreeResources();
        CHECK(!unit->used && !unit->coreUnit && !unit->scenarioId);
        place = STREAM_LevelLoadAndInit("place");
        SCENARIO_Update();
        CHECK(place && named("scna") && introduced.back() == "102/3/40" && introduced.size() == 10);

        call(script, 2, pass);
        unit = named("scna");
        CHECK(events[1] == 1 && call(script, 4) == 0 && unit && named("scnb")); // until the update
        call(script, 2);
        SCENARIO_Update();
        CHECK(events[1] == 1 && unit->used == 4 && !named("scna") && !named("scnb"));
        STREAM_FreeResources();

        // Without preload, and stopped before it is loaded
        call(script, 1);
        SCENARIO_Update();
        CHECK(introduced.size() == 14 && named("scna"));
        call(script, 2);
        SCENARIO_Update();
        STREAM_FreeResources();
        call(script, 1);
        call(script, 2);
        SCENARIO_Update();
        STREAM_FreeResources();
        CHECK(introduced.size() == 14 && !named("scna") && !named("scnb"));
        call(script, 1);
        STREAM_DumpUnit(place, false); // before the update
        CHECK(!named("scna"));
        STREAM_FreeResources();
        CHECK(STREAM_LevelLoadAndInit("place"));
        SCENARIO_Update();

        call(broken, 1); // stays without its unit
        for (int i = 0; i < 2; ++i) SCENARIO_Update();
        CHECK(call(broken, 4) == 1 && !named("broken") && named("scna"));

        // The scenariomanager stops all
        const auto before = events[1];
        auto stopAll = scriptHandler.FindScript(MANAGERSCRIPT)->blob->m_functions[0].nativeFunc;
        for (int i = 0; i < 2; ++i) {
            DataValue save{};
            stopAll(nullptr, 1, &save, nullptr);
            CHECK(events[1] == before + 3 && call(script, 4) == 0 && call(empty, 4) == 0);
        }
        SCENARIO_Update();
        CHECK(!named("scna") && named("place"));
        STREAM_FreeResources();

        call(script, 1);
        if (pass) SCENARIO_Update();
        SCENARIO_Destroy();
        SCENARIO_Destroy();
        CHECK(!named("scna") && !named("scnb") && named("place") && SCENARIO_GetAll().empty() && !script->m_scenario);
        for (uint32_t i = 0; i < 4; ++i) call(script, i); // nothing happens
        CHECK(call(script, 4) == 0 && !get(SCENARIOS).Get());
        SCENARIO_Update();
        script = empty = broken = nullptr;
        STREAM_DumpAllLevels(0, false);
        STREAM_FreeResources();
        CHECK(!collect() && !scriptHandler.FindScript(SCENARIOSCRIPT) && !ResolveObject::find(databaseFile.c_str()));
        CHECK(!getByObjectListIndex(1)->resolveObject && !getByObjectListIndex(3)->resolveObject);
        for (auto& any : StreamTracker) CHECK(!any.used);
    }
    for (auto name : {"scenario_database.drm", "scna.drm", "scnb.drm", "place.drm", "next.drm"})
        CHECK(DeleteFileA(path(pathPrefix, name).c_str()));
}

// Levels that are only there to be seen come with the one that has portals to them
static void checkBackgrounds() {
    const auto collect = [] { GarbageCollector::s_instance->Collect(); return GarbageCollector::s_instance->NumObjects(); };
    const auto named = STREAM_GetStreamUnitWithName;
    auto level = flareUnit(), city = flareUnit();
    Part& p = level[0];
    const char *names[] = {"x_background", "next", "x_background", "gone_background", "a__masterunit", nullptr};
    p.bytes.resize(BYTES + std::size(names) * 0x100);
    unlink(p, TERRAINAT + 4);
    p.local(TERRAINAT + 4, BYTES);
    p.put(TERRAINAT, uint32_t(std::size(names)) << 16);
    for (uint32_t i = 0; i < std::size(names); ++i) {
        char *name = p.bytes.data() + BYTES + i * 0x100;
        names[i] ? void(std::strcpy(name, names[i])) : void(std::memset(name, 'x', 128)); // has no end
    }
    city[0].id = 650;
    city[0].put(LEVEL + 0x18, 50);
    writeFile(path(pathPrefix, "view.drm"), build(level));
    writeFile(path(pathPrefix, "x_background.drm"), build(city));
    writeFile(path(pathPrefix, "next.drm"), build(city)); // must stay alone
    for (int pass = 0; pass < 2; ++pass) {
        introduced.clear();
        StreamUnit *unit = STREAM_LevelLoadAndInit("view");
        CHECK(unit && introduced.size() == 3 && !STREAM_IsLoading());
        unit->imfShowRange[1] = 1;
        introduced.clear();
        for (int i = 0; i < 2; ++i) STREAM_LoadBackgrounds(unit);
        StreamUnit *background = named("x_background");
        CHECK(background && background->coreUnit == unit && !background->hidden && !background->scenarioId && STREAM_IsLoading());
        CHECK(!named("next") && !named("gone_background") && !named("a__masterunit"));
        for (int i = 0; i < 2; ++i) STREAM_UpdateScenarioUnits();
        CHECK(background->StreamUnitID == 50 && background->imfShowRange[1] == 2 && !STREAM_IsLoading());
        CHECK((introduced == std::vector<std::string>{"100/1/50", "102/3/50"})); // the player is for the level
        STREAM_DumpUnit(unit, false);
        CHECK(background->used == 4 && !named("x_background"));
        STREAM_FreeResources();
        CHECK(!background->used && !collect());
    }
    for (auto name : {"view.drm", "x_background.drm", "next.drm"}) CHECK(DeleteFileA(path(pathPrefix, name).c_str()));
}

// Loads units from files through stream.cpp
static void checkStream() {
    std::snprintf(buildType, sizeof buildType, "icl%lu", GetCurrentProcessId());
    std::snprintf(pathPrefix, sizeof pathPrefix, "%s\\", buildType);
    CHECK(CreateDirectoryA(buildType, nullptr));
    playerInfo.numJensens = 2;
    playerInfo.jensens = jensens;

    const std::string names = "6\r\n1,box\r\n2,jensen\r\n3,lamp\r\n4,chair\r\n5,gone\r\n18,player\r\n";
    std::vector<char> units(4 + 3 * 132 + 2 * 8);
    drm::storeSlot(units.data(), 3);
    std::strcpy(units.data() + 4, "unit");
    std::strcpy(units.data() + 4 + 2 * 132, "last"); // the second name is unused
    // Objects that come with the unit: one that is only here, one that is placed too, then without a file,
    // not in the list, and none
    const uint16_t listed[] = {6, 4, 3, 5, 6, 5000, 0, 0};
    std::memcpy(units.data() + 4 + 3 * 132, listed, sizeof listed);
    writeFile(path(pathPrefix, "objectlist.txt"), {names.begin(), names.end()});
    writeFile(path(pathPrefix, "objlist.dat"), units);
    for (auto name : {"box", "jensen", "lamp", "player", "chair"}) {
        writeFile(path(pathPrefix, (std::string(name) + ".drm").c_str()), build({Part{0, uint32_t(name[0]), std::vector<char>(4)}}));
    }
    {
        // With neighbours, one of which is the unit of the region
        auto parts = flareUnit();
        Part& level = parts[0];
        level.bytes.resize(BYTES + 2 * 16 + 32);
        zero(level, BYTES, BYTES + 2 * 16);
        level.put(UNIT + 0x64, 2), level.local(UNIT + 0x68, BYTES);
        level.local(BYTES + 12, BYTES + 32), level.local(BYTES + 16 + 12, BYTES + 40);
        std::memcpy(level.bytes.data() + BYTES + 32, "next", 5);
        std::memcpy(level.bytes.data() + BYTES + 40, "a__masterunit", 14);
        writeFile(path(pathPrefix, "unit.drm"), build(parts));
    }
    auto broken = fixture();
    broken[0].id = 6;
    broken[0].put(ADMDAT + 0x14, 5000);
    if (native) writeFile(path(pathPrefix, "broken.drm"), build(broken));
    auto other = flareUnit(); // its script is not for units
    other.back() = unitScript("instance");
    writeFile(path(pathPrefix, "other.drm"), build(other));
    auto plain = flareUnit(); // without a type of its own
    plain[0].put(UNIT + 0x60, 0);
    writeFile(path(pathPrefix, "plain.drm"), build(plain));
    for (int start : {1, -1}) { // two spawn points
        auto spawns = plain;
        spawns[0].put(introAt(0) + 0x30, 0x12);
        spawns[0].local(introAt(0) + 0x44, EXTRA);
        spawns[0].put(UNIT + 0x150, start);
        // The lamp does not come with the level. A player always does
        for (uint32_t i = 1; i < 3; ++i) spawns[0].put(introAt(i) + 0x40, start == 1 ? 0x0200 : 0x2000);
        writeFile(path(pathPrefix, start == 1 ? "named.drm" : "first.drm"), build(spawns));
    }

    ScriptManager manager;
    ScriptManager::s_instance = &manager;
    GarbageCollector::Create();
    UnitType unitType;
    struct InstanceType final : NativeScriptType {
        InstanceType() : NativeScriptType("game", "instance") {}
        ScriptObject* CreateObject(ScriptType*) override { CHECK(false); return nullptr; }
    } instanceType;
    manager.RegisterNativeScriptType(&unitType);
    manager.RegisterNativeScriptType(&instanceType);

    ensureObjectManager();
    STREAM_Init();
    CHECK(!std::strcmp(unitNameById(0), "unit") && !std::strcmp(unitNameById(2), "last") && !unitNameById(3));
    CHECK(!std::strcmp(objectName(1), "box") && !std::strcmp(objectName(3), "lamp") && objectIdByName("JENSEN") == 2);

    StreamUnit* unit = STREAM_LevelLoadAndInit("unit");
    CHECK(unit && unit == StreamTracker && unit->StreamUnitID == 33 && STREAM_GetStreamUnitWithID(33) == unit);
    auto* object = ResolveObject::find(path(pathPrefix, "unit.drm").c_str());
    CHECK(object && (is(unit->level, object->getRootWrapped()) == !native));
    NsUnit* script = unit->scriptObject;
    CHECK(script && script->m_unit == unit && script->GetType() == scriptHandler.FindScript(UNITSCRIPT));
    CHECK(script->HasSequences());
    manager.Process(1.0f);
    CHECK(script->HasSequences());
    manager.Process(1.0f);
    CHECK(!script->HasSequences());
    script->Start(); // waits when the unit goes
    // The player was replaced, and shared markers are created once.
    CHECK((introduced == std::vector<std::string>{"100/1/33", "101/2/33", "102/3/33"}) && markersCreated == 1);
    auto* box = getByObjectListIndex(1);
    CHECK(box && box->resolveObject && box->resolveObject->m_ref == 1 && getByObjectListIndex(2) && getByObjectListIndex(3));
    auto* chair = getByObjectListIndex(4);
    CHECK(chair && chair->resolveObject && chair->resolveObject->m_ref == 1 && getByObjectListIndex(3)->resolveObject->m_ref == 2);
    CHECK((!getByObjectListIndex(5) || !getByObjectListIndex(5)->resolveObject) && !getByObjectListIndex(6));
    Level* level = unit->level;
    Intro* intros = level->admdData->objects;
    CHECK(intros[0].field3C == 0x40 && intros[1].objectListIndex == 2 && !std::strcmp(level->unitData->name, "units\\box"));
    CHECK(STREAM_LevelLoadAndInit("unit") == unit && markersCreated == 1); // is there already
    const char *master = STREAM_GetMasterUnitName(unit);
    CHECK(master && !std::strcmp(master, "a__masterunit") && !STREAM_GetMasterUnitName(nullptr));

    checkExtraData(intros);

    STREAM_DumpAllLevels(0, false);
    CHECK(unit->used == 4 && intros[0].field3C == 0 && !box->resolveObject && !chair->resolveObject && !getByObjectListIndex(3)->resolveObject);
    CHECK(!unit->scriptObject.Get() && !script->m_unit && !script->HasSequences() && GarbageCollector::s_instance->NumObjects() == 1);
    STREAM_FreeResources();
    CHECK(!unit->used && !unit->level && !scriptHandler.FindScript(UNITSCRIPT));
    GarbageCollector::s_instance->Collect();
    CHECK(!GarbageCollector::s_instance->NumObjects());

    CHECK(!ResolveObject::find(path(pathPrefix, "unit.drm").c_str()) && !DTPDataSection::getPointer(5));
    CHECK(STREAM_LevelLoadAndInit("unit") == unit && unit->StreamUnitID == 33 && markersCreated == 2);
    CHECK(unit->scriptObject.Get() && unit->scriptObject->m_unit == unit);
    intros = unit->level->admdData->objects;
    CHECK(intros[1].objectListIndex == 2);
    CHECK(getByObjectListIndex(4) && getByObjectListIndex(4)->resolveObject->m_ref == 1); // again
    checkExtraData(intros);

    CHECK(STREAM_LevelExists("other") && !STREAM_LevelExists("missing") && !STREAM_LevelExists("") && !STREAM_LevelExists(nullptr));
    for (auto name : {"broken", "missing"}) {
        if (!native && *name == 'b') continue; // x86 does not check
        for (int i = 0; i < 2; ++i) {
            introduced.clear();
            CHECK(!STREAM_LevelLoadAndInit(name) && !StreamTracker[1].used && introduced.empty() && !STREAM_GetStreamUnitWithName(name));
        }
    }
    STREAM_DumpUnit(unit, false);
    STREAM_FreeResources();
    CHECK(!DTPDataSection::getPointer(5));
    GarbageCollector::s_instance->Collect();
    unit = STREAM_LevelLoadAndInit("other");
    CHECK(unit && !unit->scriptObject.Get() && scriptHandler.FindScript(UNITSCRIPT));
    STREAM_DumpUnit(unit, false);
    STREAM_FreeResources();
    for (uint32_t type : {0u, UNITSCRIPT}) { // the default, if there is one
        manager.defaultUnitType = type;
        unit = STREAM_LevelLoadAndInit("plain");
        CHECK(unit && !unit->scriptObject.Get() == !type && (!type || unit->scriptObject->HasSequences()));
        STREAM_DumpUnit(unit, false);
        STREAM_FreeResources();
        GarbageCollector::s_instance->Collect();
    }
    // Only one of the spawn points becomes the player. IntroduceInstance ignores the others.
    for (bool named : {true, false}) {
        introduced.clear();
        unit = STREAM_LevelLoadAndInit(named ? "named" : "first");
        CHECK(unit && STREAM_GetSceneSpawn(*unit) == unit->level->admdData->objects + named);
        CHECK((introduced == (named ? std::vector<std::string>{"100/18/33", "101/2/33"} :
                                      std::vector<std::string>{"100/2/33", "101/18/33"})));
        STREAM_DumpUnit(unit, false);
        STREAM_FreeResources();
        CHECK(!getByObjectListIndex(2)->resolveObject);
        for (uint32_t wanted : {100u, 101u, 999u}) { // or the one that is asked for, if it is there
            STREAM_SetSpawnPoint(wanted);
            unit = STREAM_LevelLoadAndInit(named ? "named" : "first");
            const auto* spawn = unit ? STREAM_GetSceneSpawn(*unit) : nullptr;
            CHECK(spawn && spawn->uniqueID == (wanted == 999 ? 100u + named : wanted));
            STREAM_DumpUnit(unit, false);
            STREAM_FreeResources();
        }
        STREAM_SetSpawnPoint(0);
        GarbageCollector::s_instance->Collect();
    }
    CHECK(!GarbageCollector::s_instance->NumObjects());
    if (native) CHECK(!ResolveObject::find(path(pathPrefix, "broken.drm").c_str()));
    checkScenarios(manager);
    checkBackgrounds();

    for (auto name : {"objectlist.txt", "objlist.dat", "box.drm", "jensen.drm", "lamp.drm", "player.drm", "chair.drm", "unit.drm", "other.drm", "plain.drm", "named.drm", "first.drm"})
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
