#include "builder.h"
#include "face_fixture.h"
#include "cdcResource/CharacterData.h"
#include "cdcAnim/AnimFragment.h"
#include "cdcFile/HackFileSystem.h"
#include "cdcObjects/ObjectManager.h"
#include "cdcResource/DRMIndex.h"
#include "cdcResource/DTPDataSection.h"
#include "cdcResource/GenericSection.h"
#include "cdcResource/ObjectData.h"
#include "cdcResource/ObjectSection.h"
#include "cdcResource/ResolveObject.h"
#include "cdc/dtp/animgraphcommon.h"
#include "cdc/dtp/animationstategraph.h"
#include "cdc/dtp/soundplex.h"
#include "cdcWorld/Object.h"
#include <cstddef>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <windows.h>
#undef FindResource

#define CHECK(x) do { if (!(x)) { std::fprintf(stderr, "line %d: %s\n", __LINE__, #x); std::abort(); } } while (0)

#ifdef ICARUS_NATIVE_RESOURCES
constexpr bool native = true;
#else
constexpr bool native = false;
#endif

char pathPrefix[36]{};
namespace cdc {
HackFileSystem disk;
GenericSection generic;
DTPDataSection baseHandler;
ObjectSection object;
ResolveSection* g_resolveSections[16] = {&generic, nullptr, nullptr, nullptr, nullptr, nullptr,
                                         nullptr, &baseHandler, nullptr, nullptr, nullptr, &object};
char* FSHelper_ReadFile(const char*) { return nullptr; }
FileSystem* getDefaultFileSystem() { return &disk; }
void objectLoadCallback(void*, void*, void*, ResolveObject*) {}
}
using namespace cdc;
using Status = ObjectData::Status;

#ifndef ICARUS_NATIVE_RESOURCES
// The converter uses these serialized offsets. Check them against the reference layout.
using Base = dtp::ObjectBaseData;
static_assert(offsetof(Base, animations) == 0x3C && offsetof(Base, word40) == 0x40);
static_assert(offsetof(Base, hasAnimGraph) == 0x48 && offsetof(Base, pAnimGraph) == 0x4C);
static_assert(offsetof(Base, numHostedAnimGraphs) == 0x50 && offsetof(Base, pHostedAnimGraphs) == 0x54);
static_assert(offsetof(Base, dword58) == 0x58 && offsetof(Base, numSounds) == 0x84);
static_assert(offsetof(Base, sounds) == 0x88 && offsetof(Base, dword8C) == 0x8C);
static_assert(offsetof(Base, TuneDataPtr) == 0xBC && offsetof(Base, m_scriptTypeID) == 0xC0);
static_assert(offsetof(Base, animationsC4) == 0xC4 && offsetof(Base, dwordC8) == 0xC8);
static_assert(offsetof(Base, numModels) == 0xFC && offsetof(Base, models) == 0x100);
static_assert(offsetof(Base, dword104) == 0x104 && offsetof(Base, hasDeferredLightMaybe) == 0x12C);
static_assert(offsetof(dtp::Model, oldNumSegments) == 0x04 && offsetof(dtp::Model, oldSegmentList) == 0x0C);
static_assert(offsetof(dtp::Model, field_1C) == 0x1C && offsetof(dtp::Model, field_30) == 0x30);
static_assert(offsetof(dtp::Model, field_54) == 0x54 && offsetof(dtp::Model, renderMesh) == 0x64);
static_assert(offsetof(dtp::Model, segList) == 0x68 && offsetof(dtp::Model, boneMap) == 0x6C);
static_assert(offsetof(dtp::Model, boneMapHash) == 0x70 && offsetof(Segment, hInfo) == 0x3C);
static_assert(offsetof(SegmentList, segmentList) == 4 && offsetof(dtp::BoneMap, entries) == 8);
static_assert(sizeof(Base::SoundHandle) == 12 && sizeof(dtp::AnimGraphRootRef) == (sizeof(void*) == 4 ? 8 : 24));
#endif

constexpr uint32_t OBJECT = 7, BASE = 500, MODEL = 42, ARRAYS = 43;
constexpr uint32_t SEGLIST = 0x74, BONEMAP = 0x7C, BONES = 0x88, SEGMENTS = 0x90, OLDSEGS = 0x110, HINFO = 0x150, MARKERS = 0x178, SHAPES = 0x198, MODEL_SIZE = 0x228;
constexpr uint32_t MODELS = 0x140, ANIMS = 0x148, TUNE = 0x160, SETS = 0x170, RANGES = 0x17C, FACE = 0x184, ARCHIVE = 0x194;
static const std::vector<char> face = FaceBytes::actor();
static const uint32_t BASE_SIZE = ARCHIVE + uint32_t(face.size() + 3 & ~3);

// Object, base data (starting at `shift` within its section), one model and
// the sound and animation graph arrays.
static std::vector<Part> fixture(uint32_t shift = 0) {
    Part o{11, OBJECT, std::vector<char>(0x90)}, b{7, BASE, std::vector<char>(shift + BASE_SIZE)},
            m{0, MODEL, std::vector<char>(MODEL_SIZE)}, a{0, ARRAYS, std::vector<char>(0x90)};
    for (uint32_t at = 0; at < 0x140; ++at) b.bytes[shift + at] = char(at);
    for (uint32_t at = 4; at < 0x8C; ++at) o.bytes[at] = char(at);
    std::memcpy(&o.bytes[0x8C], "obj", 4);
    o.cross(0, 1, shift);
    o.local(4, 0x20);
    o.local(0x5C, 0x8C);
    b.put(shift + 0x38, 2);
    b.local(shift + 0x3C, shift + ANIMS);
    b.local(shift + 0xBC, shift + TUNE);
    b.put(shift + 0xFC, 2 | 0xAAAA0000u); // the upper half is unrelated padding
    b.local(shift + 0x100, shift + MODELS);
    b.cross(shift + MODELS, 2, 0);
    b.byId(shift + MODELS + 4, 0, 999); // absent, so a null element
    b.put(shift + ANIMS, 0x00020001);
    b.put(shift + ANIMS + 12, 0x00040003);
    std::memcpy(&b.bytes[shift + TUNE], "TUNE", 4);
    b.local(shift + 0xB8, shift + FACE);
    b.local(shift + FACE + 4, shift + ARCHIVE);
    b.put(shift + FACE + 8, uint32_t(face.size()));
    b.put(shift + FACE + 12, 14);
    std::memcpy(&b.bytes[shift + ARCHIVE], face.data(), face.size());
    b.put(shift + 0xA0, 1); // number 3 has the second bone
    b.local(shift + 0xA4, shift + SETS);
    b.put(shift + SETS, 3);
    b.put(shift + SETS + 4, 1);
    b.local(shift + SETS + 8, shift + RANGES);
    b.put(shift + RANGES, 0x3F800000);
    b.put(shift + RANGES + 4, 1 | 1 << 16);
    b.put(shift + 0x48, 1);
    b.cross(shift + 0x4C, 3, 0x18);
    b.put(shift + 0x50, 2);
    b.cross(shift + 0x54, 3, 0x20);
    b.put(shift + 0x84, 2);
    b.cross(shift + 0x88, 3, 0);
    a.local(0, 0x38); // sounds[0], silence
    a.local(0x3C, 0x40);
    a.put(0x40, 0x3F800000);
    a.put(4, 0x00060005);
    a.put(8, 0x11111111);
    a.byId(12, 0, 999); // sounds[1] has an absent target
    a.put(16, 0x00080007);
    a.put(20, 0x22222222);
    a.local(0x18, 0x50); // graphs[0]
    a.local(0x1C, 0x30);
    a.byId(0x20, 0, 999); // hosted[0] is null
    a.byId(0x24, 0, 999);
    a.local(0x28, 0x70); // hosted[1]
    a.local(0x2C, 0x34);
    a.put(0x30, 0x00020001);
    a.put(0x34, 0x00040003);
    for (uint32_t at = 4; at < MODEL_SIZE; ++at) m.bytes[at] = char(at);
    std::memcpy(m.bytes.data(), "MDL0", 4);
    m.put(0x04, 1);
    m.local(0x0C, OLDSEGS);
    m.byId(0x64, 0, ARRAYS); // stands in for a render mesh
    m.local(0x68, SEGLIST);
    m.local(0x6C, BONEMAP);
    m.put(SEGLIST, 2);
    m.local(SEGLIST + 4, SEGMENTS);
    m.put(BONEMAP, 2);
    m.local(BONEMAP + 8, BONES);
    m.local(SEGMENTS + 0x3C, HINFO);
    m.put(HINFO + 0x10, 1);
    m.local(HINFO + 0x14, MARKERS);
    for (uint32_t at : {0x00, 0x08, 0x18}) m.put(HINFO + at, 1);
    m.put(HINFO + 0x20, 1);
    m.local(HINFO + 0x24, SHAPES);
    m.local(HINFO + 0x04, SHAPES);
    m.local(HINFO + 0x0C, SHAPES);
    m.local(HINFO + 0x1C, SHAPES + 0x50);
    m.byId(SEGMENTS + 0x7C, 0, 999);
    m.byId(OLDSEGS + 0x3C, 0, 999);
    return {o, b, m, a};
}

static void byReferenceId(Part& o, uint32_t id) {
    o.fixups[1].clear();
    o.byId(0, 7, id);
}

// The reader must agree for both storage policies, for fresh and cached blocks.
template<SectionRecord::Storage storage>
static void checkReader() {
    auto read = [](std::vector<Part> sections, auto check, bool filterBase = false) {
        sections[0].type = 0; // plain bytes. ObjectSection is tested separately.
        auto data = build(sections);
        drm::Plan plan;
        CHECK(drm::decode(data.data(), data.size(), plan));
        if (filterBase) plan.sections[1].languages = 2;
        {
            SectionRecord first, second;
            auto load = [&](SectionRecord& r) {
                auto copy = data;
                CHECK(r.load<storage>(plan, copy.data(), g_resolveSections, 1,
                    [](uint32_t, ResolveSection&, uint32_t) {}));
            };
            load(first);
            check(first, readObjectData(first, 0));
            load(second);
            CHECK(filterBase || !second.get(1)->fresh);
            check(second, readObjectData(second, 0));
        }
        CHECK(!baseHandler.GetBasePointer(BASE) && generic.FindResource(MODEL) == UINT32_MAX);
    };
    auto expect = [](Status status) {
        return [status](const SectionRecord&, const ObjectData& d) {
            CHECK(d.status == status);
            CHECK(!d.base && !d.models && !d.animations && !d.tuneData && !d.numModels && !d.numAnims);
        };
    };
    for (uint32_t shift : {0u, 16u})
        read(fixture(shift), [shift](const SectionRecord& r, const ObjectData& d) {
            const auto base = uintptr_t(baseHandler.GetBasePointer(BASE)) + shift;
            CHECK(d.status == Status::Ready && d.base == base);
            CHECK(d.numModels == 2 && d.numAnims == 2);
            CHECK(d.models == base + MODELS && d.animations == base + ANIMS && d.tuneData == base + TUNE);
            std::vector<uintptr_t> models;
            CHECK(objectfile::readPointers(r, d.models, 2, models) == Status::Ready);
            CHECK(models.size() == 2 && models[0] && !models[1]);
            CHECK(!std::memcmp(reinterpret_cast<void*>(models[0]), "MDL0", 4));
            std::vector<uintptr_t> kept{1};
            CHECK(objectfile::readPointers(r, d.models, 0x10000, kept) == Status::Invalid);
            CHECK(objectfile::readPointers(r, 4, 1, kept) == Status::External && kept.size() == 1);
        });
    read(fixture(), expect(Status::Missing), true);
    auto s = fixture();
    s[0].fixups[1].clear(); // raw word without a relocation is not an address
    s[0].put(0, 0xdeadbeef);
    read(s, expect(Status::Missing));
    s = fixture();
    byReferenceId(s[0], 501);
    read(s, expect(Status::Null));
    s = fixture();
    s[0].fixups[1].clear();
    s[0].cross(0, 1, BASE_SIZE - 0x12F); // one byte short
    read(s, expect(Status::Invalid));
    s = fixture();
    s[1].put(0x38, 0x10000);
    read(s, expect(Status::Invalid));
    s = fixture();
    s[1].put(0x38, BASE_SIZE / 12); // leaves the section
    read(s, expect(Status::Invalid));
    s = fixture();
    s[1].put(0xFC, BASE_SIZE);
    read(s, expect(Status::Invalid));
}

static std::string path(const char* name) { return std::string(pathPrefix) + name + ".drm"; }
static void write(const char* name, const std::vector<char>& bytes) {
    FILE* f = std::fopen(path(name).c_str(), "wb");
    CHECK(f && std::fwrite(bytes.data(), 1, bytes.size(), f) == bytes.size());
    CHECK(std::fclose(f) == 0);
}
static ResolveObject* load(const char* name) {
    auto* r = ResolveObject::create(path(name).c_str(), nullptr, nullptr, nullptr, nullptr,
                                    nullptr, nullptr, 0, FileRequest::NORMAL);
    disk.processAll();
    return r;
}
// Mirrors requestObject, which needs the game shell and UI to link.
static ObjectTracker* request(const char* name) {
    auto* t = getByObjectListIndex(OBJECT);
    if (!t) t = allocObjectSlot(OBJECT, 1);
    CHECK(t && !t->resolveObject);
    auto* r = ResolveObject::create(path(name).c_str(), nullptr, nullptr, nullptr, nullptr,
                                    objectCancelCallback, t, 0, FileRequest::NORMAL);
    CHECK(!r->failed);
    t->resolveObject = r;
    return t;
}
static uint32_t slot() { return g_objectManager->objectList->entries[OBJECT-1].slot; }
static void checkEmpty() {
    CHECK(slot() == UINT32_MAX && !getByObjectListIndex(OBJECT));
    CHECK(!baseHandler.GetBasePointer(BASE) && generic.FindResource(MODEL) == UINT32_MAX);
    CHECK(object.FindResource(OBJECT) == UINT32_MAX);
    CHECK(!disk.hasRequests() && drmIndex.loadedSections.empty() && drmIndex.sectionHeaders.empty());
}

static const char* rawModel() { return static_cast<char*>(generic.GetBasePointer(generic.FindResource(MODEL))); }

static void checkModel(dtp::Model* m) {
    const auto* raw = rawModel();
    CHECK(m && (reinterpret_cast<char*>(m) == raw) == !native);
    CHECK(m->oldNumSegments == 1 && m->numVirtSegments == 0x0b0a0908);
    CHECK(m->field_1C == 0x1f1e1d1c && m->field_28 == 0x2b2a2928 && m->field_30 == 0x33323130);
    CHECK(m->field_40 == 0x43424140 && m->field_54 == 0x57565554 && m->field_60 == 0x63626160);
    CHECK(m->boneMapHash == 0x73727170);
    CHECK((void*)m->renderMesh == generic.GetBasePointer(generic.FindResource(ARRAYS)));
    CHECK(m->GetNumSegments() == 2 && m->GetSegmentList() == m->segList->segmentList);
    auto segment = [&](const Segment& s, uint32_t at) {
        CHECK(!std::memcmp(&s.pad0, raw + at, 0x20) && !std::memcmp(&s.pivot, raw + at + 0x20, 16));
        CHECK(!std::memcmp(&s.flags, raw + at + 0x30, 8) && !std::memcmp(&s.parent, raw + at + 0x38, 4));
    };
    segment(m->GetSegmentList()[0], SEGMENTS);
    segment(m->GetSegmentList()[1], SEGMENTS + 0x40);
    segment(m->oldSegmentList[0], OLDSEGS);
    const HInfo* info = m->GetSegmentList()[0].hInfo;
    CHECK(info && !m->GetSegmentList()[1].hInfo && !m->oldSegmentList[0].hInfo);
    CHECK(info->numMarkers == 1 && reinterpret_cast<const char*>(info->markers) == raw + MARKERS);
    CHECK(info->numSpheres == 1 && info->numBoxes == 1 && info->numCapsules == 1 && info->numHulls == 1);
    CHECK(reinterpret_cast<const char*>(info->spheres) == raw + SHAPES && reinterpret_cast<const char*>(info->boxes) == raw + SHAPES);
    CHECK(reinterpret_cast<const char*>(info->capsules) == raw + SHAPES + 0x50 && reinterpret_cast<const char*>(info->hulls) == raw + SHAPES);
    CHECK(m->boneMap->count == 2 && m->boneMap->pad == 0x83828180);
    CHECK(m->boneMap->entries[0].boneID == 0x8988 && m->boneMap->entries[1].boneIndex == 0x8f8e);
}

static void checkBase(const dtp::ObjectBaseData* d, const Object* o, char* raw) {
    CHECK(d && (reinterpret_cast<char*>(const_cast<dtp::ObjectBaseData*>(d)) == raw) == !native);
    const auto* model = rawModel();
    const auto* arrays = static_cast<char*>(generic.GetBasePointer(generic.FindResource(ARRAYS)));
    CHECK(d->numModels == 2 && d->models == o->models);
    CHECK(d->numAnims == 2 && d->animations == o->animations && d->TuneDataPtr == raw + TUNE);
    CHECK(d->hasAnimGraph == 1);
    if (native) CHECK(d->pAnimGraph[0].graph && !d->pAnimGraph[0].graph->numStates && !d->pAnimGraph[0].graph->numEdges);
    else CHECK(reinterpret_cast<const char*>(d->pAnimGraph[0].graph) == arrays + 0x50);
    CHECK(d->pAnimGraph[0].ext->mode == 1 && d->pAnimGraph[0].ext->animId == 2);
    CHECK(d->numHostedAnimGraphs == 2);
    CHECK(!d->pHostedAnimGraphs[0].graph && !d->pHostedAnimGraphs[0].ext);
    if (native) CHECK(d->pHostedAnimGraphs[1].graph && !d->pHostedAnimGraphs[1].graph->numStates && !d->pHostedAnimGraphs[1].graph->numEdges);
    else CHECK(reinterpret_cast<const char*>(d->pHostedAnimGraphs[1].graph) == arrays + 0x70);
    CHECK(d->pHostedAnimGraphs[1].ext->animId == 4);
    CHECK(d->numSounds == 2 && (reinterpret_cast<const char*>(d->sounds[0].m_plex) == arrays + 0x38) == !native);
    CHECK(d->sounds[0].m_plex->m_type == 0 && *static_cast<float*>(d->sounds[0].m_plex->m_data) == 1);
    CHECK(d->sounds[0].word4 == 5 && d->sounds[0].word6 == 6 && d->sounds[0].dword8 == 0x11111111);
    CHECK(!d->sounds[1].m_plex && d->sounds[1].word4 == 7 && d->sounds[1].dword8 == 0x22222222);
    // First and last scalar of every run between pointers.
    CHECK(d->dword0 == 0x03020100 && d->byte18_lod1_rmi_selector_maybe == 0x18 && d->word30 == 0x3130);
    CHECK(d->word40 == 0x4140 && d->dword44 == 0x47464544 && d->dword58 == 0x5b5a5958 && d->dword80 == 0x83828180);
    CHECK(d->dword8C == 0x8f8e8d8c && d->m_scriptTypeID == 0xc3c2c1c0);
    CHECK(d->dwordC8 == 0xcbcac9c8 && d->dwordF8 == 0xfbfaf9f8 && d->dword104 == 0x07060504);
    CHECK(d->baseObject_objectListIndex == 0x1918 && d->hasDeferredLightMaybe == 0x2f2e2d2c);
    CHECK(d->isHighlighted == 0x3c && d->highlightFromAnyAngle == 0x3d);
}

static void checkObject(const Object* o, uint32_t shift) {
    auto* base = static_cast<char*>(baseHandler.GetBasePointer(BASE)) + shift;
    CHECK(o && o == objects[slot()].objBlob && o->trackerID == slot());
    CHECK(o->dtpDataCopy == o->dtpData);
    CHECK(o->boneSets && !o->boneSets[2] && o->boneSets[3] && !o->boneSets[3][0].weight && !o->boneSets[3][0].lastBone);
    CHECK(o->boneSets[3][1].weight == 1 && o->boneSets[3][1].lastBone == 1 && o->boneSets[3][2].lastBone == -1);
    CHECK(o->character && o->character->face.bones.size() == 2 && o->character->face.firstSegment == 14 && o->character->barks.barks.empty());
    checkBase(o->dtpData, o, base);
    CHECK(o->numModels == 2 && o->models && !o->models[1]);
    checkModel(o->models[0]);
    CHECK(o->numAnims == 2 && o->animations[0].animID == 1 && o->animations[1].word2 == 4);
    CHECK(o->data == base + TUNE && !std::strcmp(o->name, "obj"));
    // Relocations stay relative to the serialized payload.
    const auto* raw = static_cast<const char*>(object.GetResolveBasePointer(slot()));
    CHECK(reinterpret_cast<const char*>(o->punsigned4) == raw + 0x20);
    CHECK((raw == reinterpret_cast<const char*>(o)) == !native);
    // Scalars on both sides of every widened pointer.
    CHECK(o->dword8 == 0x0b0a0908 && o->word20 == 0x2120);
    CHECK(o->f22[0] == 0x22 && o->f22[9] == 0x2b && o->dword2C == 0x2f2e2d2c && o->dword30 == 0x33323130);
    CHECK(o->word34 == 0x3534 && o->numPatterns == 0x3b3a && o->word3C == 0x3d3c && o->f3E[1] == 0x3f);
    CHECK(o->patterns == 0x4b4a4948 && o->dword50 == 0x53525150 && o->dword60 == 0x63626160);
    CHECK(o->word64 == 0x6564 && o->word6A == 0x6b6a && o->dword6C_lod1_distance_maybe == 0x6f6e6d6c);
    CHECK(o->byte74_lod1_model_selector_maybe == 0x74 && o->byte75_lod2_model_selector_maybe == 0x75);
    CHECK(o->dword78 == 0x7b7a7978 && o->dword88 == 0x8b8a8988);
}

static void checkConstruct() {
    for (uint32_t shift : {0u, 16u}) {
        write("a", build(fixture(shift)));
        auto* r = load("a");
        CHECK(isLoaded(r));
        checkObject(static_cast<Object*>(r->getRootWrapped()), shift);
        r->Release();
        checkEmpty();
    }
    auto s = fixture();
    byReferenceId(s[0], BASE);
    write("a", build(s));
    auto* r = load("a");
    checkObject(static_cast<Object*>(r->getRootWrapped()), 0);
    r->Release();
    checkEmpty();

    // Null reference, then a target whose handler is absent.
    for (bool filtered : {false, true}) {
        s = fixture();
        if (filtered) {
            s[1].type = 5;
            s[0].put(0, 0xdeadbeef);
        } else byReferenceId(s[0], 501);
        // The object's own model array is unresolved here.
        s[0].put(0x40, 0);
        write("a", build(s));
        r = load("a");
        auto* o = static_cast<Object*>(r->getRootWrapped());
        CHECK(isLoaded(r) && o && !o->dtpData && o->trackerID == slot() && !o->models);
        r->Release();
        checkEmpty();
    }

    // Malformed base data rejects the resource and releases every section.
    s = fixture();
    s[1].put(0xFC, BASE_SIZE);
    write("a", build(s));
    r = load("a");
    CHECK(r->failed && !isLoaded(r) && !ResolveObject::find(path("a").c_str()));
    r->Release();
    checkEmpty();
    auto* t = request("a");
    disk.processAll();
    CHECK(t->state == 0 && !t->resolveObject && !t->objBlob);
    checkEmpty();

    // Oversized sound and graph arrays. x86 leaves them unchecked, as before.
    for (uint32_t site : {0x48u, 0x50u, 0x84u}) {
        s = fixture();
        s[1].put(site, site == 0x84 ? 6 : 0x20000001);
        write("a", build(s));
        r = load("a");
        CHECK(r->failed == native && isLoaded(r) == !native);
        r->Release();
        checkEmpty();
    }

    // A malformed sound
    s = fixture();
    s[3].put(0x38, UINT32_MAX);
    write("a", build(s));
    r = load("a");
    CHECK(r->failed == native);
    r->Release();
    checkEmpty();

    // Malformed animation graphs: a truncated state table, and an address that is none
    for (int kind = 0; kind < 2; ++kind) {
        s = fixture();
        if (kind == 0) s[3].put(0x50, 5);
        else s[3].put(0x74, 0x10);
        write("a", build(s));
        r = load("a");
        CHECK(r->failed == native && isLoaded(r) == !native);
        r->Release();
        checkEmpty();
    }

    // Malformed models. x86 leaves them unchecked, as before.
    for (int kind = 0; kind < 12; ++kind) {
        s = fixture();
        auto& model = s[2];
        if (kind == 0) model.put(0x04, 100);
        if (kind == 1) model.put(SEGLIST, 100);
        if (kind == 2) model.put(SEGLIST, 0x80000001);
        if (kind == 3) model.put(BONEMAP, 0x40000001);
        if (kind == 4) model.fixups[4].push_back(0x10 / 4), model.put(0x10, MODEL); // unknown pointer, tolerated
        if (kind == 6) model.put(HINFO + 0x10, 6); // more markers than there are
        if (kind == 7) model.put(HINFO, 5); // and shapes
        if (kind == 8) model.put(HINFO + 0x08, 2);
        if (kind == 9) model.put(HINFO + 0x18, 2);
        if (kind == 10) model.put(HINFO + 0x18, 0x04000001);
        if (kind == 11) model.put(HINFO + 0x20, 2);
        if (kind == 5) { // one byte short
            auto& table = s[1].fixups[1];
            table.erase(table.begin(), table.begin() + 2);
            s[1].cross(MODELS, 2, MODEL_SIZE - 0x73);
        }
        write("a", build(s));
        r = load("a");
        CHECK(r->failed == (native && kind != 4) && isLoaded(r) == !r->failed);
        r->Release();
        checkEmpty();
    }
    // Without a segment list the old array is used. Both table entries name one model.
    s = fixture();
    s[2].put(0x04, 1);
    auto& locals = s[2].fixups[0];
    for (size_t i = 0; i < locals.size(); i += 2)
        if (locals[i] == 0x68) { locals.erase(locals.begin() + i, locals.begin() + i + 2); break; }
    s[2].put(0x68, 0);
    s[1].fixups[4].clear();
    s[1].cross(MODELS + 4, 2, 0);
    write("a", build(s));
    r = load("a");
    CHECK(isLoaded(r));
    auto* o2 = static_cast<Object*>(r->getRootWrapped());
    CHECK(o2->models[0] && o2->models[0] == o2->models[1] && !o2->models[0]->segList);
    CHECK(o2->models[0]->GetNumSegments() == 1);
    CHECK(o2->models[0]->GetSegmentList() == o2->models[0]->oldSegmentList && o2->models[0]->oldSegmentList);
    r->Release();
    checkEmpty();

    // A payload too short to construct is skipped like any rejected section.
    s = fixture();
    s[0].bytes.resize(0x74);
    s[0].fixups[0].clear();
    write("a", build(s));
    r = load("a");
    CHECK(isLoaded(r) && !r->getRootWrapped());
    r->Release();
    checkEmpty();

    // Base data from a dependency, directly and through intermediate resources.
    s = fixture();
    auto dependency = s;
    dependency[0] = {0, 900, {'P','A','D','0'}};
    byReferenceId(s[0], BASE);
    s.resize(1);
    write("a", build(s, "dep"));
    write("dep", build(dependency));
    r = load("a");
    CHECK(!r->failed && isLoaded(r));
    checkObject(static_cast<Object*>(r->getRootWrapped()), 0);
    r->Release();
    checkEmpty();
    const std::vector<Part> filler{{0, 901, {'P','A','D','1'}}};
    write("a", build(s, std::string("mid\0mid2", 8)));
    write("mid", build(filler, "dep"));
    write("mid2", build(filler, "dep")); // diamond
    r = load("a");
    checkObject(static_cast<Object*>(r->getRootWrapped()), 0);
    // The dependency outlives its own requester while the object needs it.
    auto* d = load("dep");
    CHECK(d->m_ref == 3 && d->Release() == 2);
    checkObject(static_cast<Object*>(r->getRootWrapped()), 0);
    r->Release();
    checkEmpty();

    // Dependency blocks are bounds checked on both widths.
    auto bad = dependency;
    bad[1].put(0xFC, BASE_SIZE);
    write("a", build(s, "dep"));
    write("dep", build(bad));
    r = load("a");
    CHECK(r->failed);
    r->Release();
    checkEmpty();

    // Loaded, but not a dependency: nothing would keep the data alive. x86
    // retains the reference behavior. The native path must refuse.
    write("a", build(s));
    write("dep", build(dependency));
    d = load("dep");
    r = load("a");
    CHECK(r->failed == native && isLoaded(r) == !native);
    if (!native) checkObject(static_cast<Object*>(r->getRootWrapped()), 0);
    r->Release();
    CHECK(isLoaded(d) && baseHandler.GetBasePointer(BASE));
    d->Release();
    checkEmpty();
}

static void checkOwnership() {
    write("a", build(fixture()));
    write("b", build(fixture()));
    // Either owner may go first. The object lives until the last one.
    for (bool firstReleasesFirst : {true, false}) {
        auto* t = request("a");
        disk.processAll();
        auto* a = t->resolveObject;
        CHECK(t->state == 2 && t->refCount == 1);
        auto* blob = t->objBlob;
        auto* b = load("b");
        CHECK(t->refCount == 2 && t->objBlob == blob && b->getRootWrapped() == blob);
        (firstReleasesFirst ? a : b)->Release();
        CHECK(t->state == 2 && t->refCount == 1 && t->objBlob == blob && slot() == uint32_t(t - objects));
        CHECK(t->resolveObject == (firstReleasesFirst ? nullptr : a));
        CHECK(blob->trackerID == slot() && baseHandler.GetBasePointer(BASE) && blob->dtpData->numSounds == 2);
        (firstReleasesFirst ? b : a)->Release();
        checkEmpty();
    }
    // Cancel before any data arrives.
    auto* t = request("a");
    CHECK(t->state == 1 && !t->objBlob && object.FindResource(OBJECT) == slot() && !object.GetBasePointer(slot()));
    t->resolveObject->Release();
    CHECK(t->state == 0 && !t->resolveObject);
    disk.processAll();
    checkEmpty();
    // Cancel after another DRM supplied the object.
    auto* b = load("b");
    t = request("a");
    CHECK(t->state == 2 && t->refCount == 1);
    t->resolveObject->Release();
    CHECK(t->state == 2 && t->objBlob && !t->resolveObject);
    disk.processAll();
    checkObject(t->objBlob, 0);
    b->Release();
    checkEmpty();
    // The other DRM comes and goes while the request is still pending.
    b = load("b");
    t = request("a");
    b->Release();
    CHECK(t->state == 1 && t->refCount == 1 && !t->objBlob && t->resolveObject);
    disk.processAll();
    CHECK(t->state == 2 && t->refCount == 1);
    checkObject(t->objBlob, 0);
    t->resolveObject->Release();
    checkEmpty();
}

int main() {
    std::snprintf(pathPrefix, sizeof pathPrefix, "ic-object-%lu", GetCurrentProcessId());
    CHECK(CreateDirectoryA(pathPrefix, nullptr));
    std::strcat(pathPrefix, "\\");
    // Without an object list there is nowhere to register an object.
    bool cached = true;
    CHECK(object.StartResource(OBJECT, 0, 0x90, cached) == UINT32_MAX && !cached);
    g_objectManager = new ObjectManager;
    auto* list = static_cast<ObjectList*>(std::malloc(sizeof(ObjectList) + 8 * sizeof(ObjectList::Entry)));
    CHECK(list);
    list->count = 8;
    for (int i = 0; i < 8; ++i) list->entries[i] = {nullptr, UINT32_MAX};
    g_objectManager->objectList = list;
    CHECK(object.StartResource(9, 0, 0x90, cached) == UINT32_MAX);

    checkReader<SectionRecord::Storage::NativeTable>();
#ifndef ICARUS_NATIVE_RESOURCES
    checkReader<SectionRecord::Storage::X86Payload>();
#endif
    checkConstruct();
    checkOwnership();

    for (auto name : {"a", "b", "dep", "mid", "mid2"}) CHECK(DeleteFileA(path(name).c_str()));
    pathPrefix[std::strlen(pathPrefix)-1] = 0;
    CHECK(RemoveDirectoryA(pathPrefix));
    std::free(list);
    delete g_objectManager;
    std::printf("%zu-bit object construction passed\n", sizeof(void*)*8);
}
