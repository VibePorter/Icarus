#include "render.h"
#include "heap.h"
#include "cdcFile/FileHelpers.h"
#include "cdcFile/HackFileSystem.h"
#include "cdcLocale/localstr.h"
#include "cdcResource/DTPDataSection.h"
#include "cdcResource/Specialisation.h"
#include "cdcResource/WaveSection.h"
#include "cdcSound/CinematicCues.h"
#include "cdcSound/Microphone.h"
#include "cdcSound/SfxMarkerConvert.h"
#include "cdcSound/Sound.h"
#include "cdcSound/SoundConvert.h"
#include "cdcSound/SoundPlexAssignment.h"
#include "cdcSound/SoundPlexEnvelope.h"
#include "cdcSound/SoundPlexStitching.h"
#include "cdcSound/SoundPlexStream.h"
#include "cdcSound/SoundPlexTimeIn.h"
#include "cdcSound/SoundPlexWave.h"
#include "cdcSound/Voice.h"
#include "cdcSound/sfxmarker.h"
#include "cdcWorld/StreamUnit.h"
#include "cdcWorld/stream.h"
#include <functional>
#include <string>

using Plex = dtp::SoundPlex;
using Marker = dtp::sfxmarker;

// Stand-ins for streams and the disk. They log what the engine asked for. Waves play on the silent device.
static std::vector<std::string> events;
static bool heard(std::vector<std::string> expected) {
    const bool same = events == expected;
    events.clear();
    return same;
}

char pathPrefix[36]{};
StreamUnit StreamTracker[80];
static uint32_t languageMask = 0xBFFF0001; // DX11, English
void Specialisation::BlockingChange(uint32_t mask) { languageMask = mask; }

namespace cdc {
static DTPDataSection dtpHandler;
static WaveSection waveHandler;
ResolveSection* g_resolveSections[16] = {nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, &waveHandler, &dtpHandler};

SoundPlexStream::SoundPlexStream(void* data, Controls* c, Controls3d* c3d, SoundOwner* owner) : SoundPlexSingleChild(c, c3d, owner) {
    events.push_back(std::string("stream ") + static_cast<Plex::Stream*>(data)->m_streamName);
}
SoundPlex* SoundPlexStream::Update(float) { delete this; return nullptr; }
void SoundPlexStream::End(EndType type) { events.push_back("end " + std::to_string(type)); }

struct Files final : HackFileSystem {
    uint32_t getLanguageMask() override { return languageMask; }
};
FileSystem* getDefaultFileSystem() {
    static Files files;
    return &files;
}

char* FSHelper_ReadFile(const char*) { // locals.bin with four strings, one of them absent
    constexpr char text[] = "zero\0two\0three";
    const uint32_t words[] = {0, 4, 24, 0, 29, 33};
    auto* bytes = new char[sizeof(words) + sizeof(text)];
    std::memcpy(bytes, words, sizeof(words));
    std::memcpy(bytes + sizeof(words), text, sizeof(text));
    return bytes;
}
}

constexpr uint32_t ROOT = 100, REFERENCED = 101, MARKER = 102, WAVE = 77;
// Section 0: a choice list with all kinds of nodes
constexpr uint32_t LIST = 0x08, NODES = 0x20, TABLE = 0x60, SILENCE = 0x80, ASSIGNMENT = 0x84, WAVEDATA = 0x88,
                   REFERENCE = 0x8C, STREAM = 0x90, ENVELOPE = 0xA4, UNKNOWN = 0xA8, NAME = 0xB0, BYTES = 0xB8;
enum Node { kSilence, kAssignment, kStream, kWave, kReference, kEnvelope, kStitching };
constexpr uint32_t nodeAt(uint32_t i) { return NODES + i * 8; }
// Section 2: a marker with four triggers
constexpr uint32_t AT = 0x10, SOUNDS = 0x50, TRIGGERS = 0x5C, REFS0 = 0xBC, REFS1 = 0xC4, REFS2 = 0xD0, MARKERBYTES = 0xD4;
constexpr uint32_t triggerAt(uint32_t i) { return TRIGGERS + i * 0x18; }

static uint32_t real(float v) { uint32_t w; std::memcpy(&w, &v, 4); return w; }
static void put(Part& p, uint32_t at, std::vector<uint32_t> words) { for (uint32_t v : words) { p.put(at, v); at += 4; } }

static std::vector<Part> fixture() {
    Part p{7, ROOT, std::vector<char>(BYTES)}, r{7, REFERENCED, std::vector<char>(12)},
        m{7, MARKER, std::vector<char>(MARKERBYTES)}, w{6, WAVE, std::vector<char>(20)};
    p.resourceType = r.resourceType = 13;

    p.put(0, 8);
    p.local(4, LIST);
    put(p, LIST, {8, 0, 0, 0xAAAA0907, 0});
    p.local(LIST + 4, TABLE);
    p.local(LIST + 8, NODES);
    const uint32_t types[] = {0, 5, 4, 3, 1, 6, 16}, data[] = {SILENCE, ASSIGNMENT, STREAM, WAVEDATA, REFERENCE, ENVELOPE, UNKNOWN};
    for (uint32_t i = 0; i < 7; ++i) {
        p.put(nodeAt(i), types[i]);
        p.local(nodeAt(i) + 4, data[i]);
    }
    const uint32_t order[] = {kAssignment, kStream, kWave, kReference, 0, kEnvelope, kStitching, kSilence};
    for (uint32_t i = 0; i < 8; ++i)
        if (i != 4) p.local(TABLE + i * 4, nodeAt(order[i]));
    p.byId(TABLE + 4 * 4, 7, 999); // absent
    p.put(SILENCE, real(2.5f));
    p.local(ASSIGNMENT, nodeAt(kSilence));
    p.put(WAVEDATA, WAVE);
    p.put(REFERENCE, REFERENCED);
    put(p, STREAM, {0, 0x55060504, 0x0B0A0908, 0x0F0E0D0C, 0x13121110});
    p.local(STREAM, NAME);
    p.local(ENVELOPE, nodeAt(kSilence));
    put(p, UNKNOWN, {0x11, 0x22});
    std::memcpy(&p.bytes[NAME], "a/b.mul", 8);

    r.local(4, 8);
    r.put(8, real(0.5f));

    put(m, AT, {real(10), real(20), real(30), real(1), real(4), real(5), real(6), real(7), 0x20202020, 0, 0, 3, 4, 0, 0});
    m.local(AT + 0x28, SOUNDS);
    m.local(AT + 0x34, 0); // the same nodes again, not used
    m.local(AT + 0x38, TRIGGERS);
    m.byId(SOUNDS, 7, ROOT);
    m.cross(SOUNDS + 4, 0, nodeAt(kStream));
    m.byId(SOUNDS + 8, 7, 999); // absent
    // Flags are enabled:1, condition:2, action:4. The perimeter is a radius, a distance and always:1.
    put(m, triggerAt(0), {0, 0, 0, 0, 0xAAAA | 2u << 16, 0});             // at the start: play 0 and 1
    put(m, triggerAt(1), {1 << 1, real(5), 0, 1, 0xAAAA | 3u << 16, 0});  // enter: play 2 (absent), none and 1
    put(m, triggerAt(2), {2 << 1 | 1 << 3, real(5), 0, 1, 3 | 1u << 16, 0}); // exit: end 1
    put(m, triggerAt(3), {2 << 3, 0, 0, 0, 0x55550705, 0x1234});          // at the start: a variable
    m.local(triggerAt(0) + 0x14, REFS0);
    m.local(triggerAt(1) + 0x14, REFS1);
    m.local(triggerAt(2) + 0x14, REFS2);
    put(m, REFS0, {0, 1, 2, UINT32_MAX, 1, 1});

    put(w, 0, {44100, 0, 0, 90, 0x31425346});
    return {p, r, m, w};
}

static bool load(SectionRecord& record, const std::vector<Part>& parts) {
    auto bytes = build(parts);
    drm::Plan plan;
    CHECK(drm::decode(bytes.data(), bytes.size(), plan));
    return record.load<storage>(plan, bytes.data(), g_resolveSections, 1,
        [](uint32_t, ResolveSection& handler, uint32_t id) { handler.HandleResourceEnd(id, nullptr); });
}
static uintptr_t payload(const SectionRecord& record, uint32_t section) {
    return reinterpret_cast<uintptr_t>(record.get(section)->base());
}

template<class T> static T* playing(const SoundHandle& handle) { return handle.isSet() ? dynamic_cast<T*>(handle->plex) : nullptr; }

static auto& voices = Voice::s_voiceCollection;
static bool hasSample() { auto* wave = waveHandler.WaveFind(WAVE); return wave && wave->sample; }

static void checkTree(Plex* root, const char* raw) {
    CHECK(root && root->m_type == Plex::SoundPlexSelector_ChoiceList);
    auto& list = *static_cast<Plex::ChoiceList*>(root->m_data);
    CHECK(list.m_numSounds == 8 && list.m_sequence == 7 && list.m_trackType == 9 && list.m_counter == 0);
    auto** sounds = list.m_sounds;
    // Shared nodes stay shared
    CHECK(!sounds[4] && static_cast<Plex::Assignment*>(sounds[0]->m_data)->m_sound == sounds[7]);
    CHECK(*static_cast<Plex**>(sounds[5]->m_data) == sounds[7]);
    CHECK(*static_cast<float*>(sounds[7]->m_data) == 2.5f && *static_cast<uint32_t*>(sounds[3]->m_data) == REFERENCED);
    const auto& stream = *static_cast<Plex::Stream*>(sounds[1]->m_data);
    CHECK(stream.m_streamName == raw + NAME && stream.byte4 == 4 && stream.m_priorityStream == 5 && stream.byte6 == 6);
    CHECK(stream.dword8 == 0x0B0A0908 && stream.dwordC == 0x0F0E0D0C);
    CHECK(stream.byte10 == 0x10 && stream.byte11 == 0x11 && stream.stringIndex12 == 0x1312);
    CHECK(sounds[6]->m_type == 16 && sounds[6]->m_data == raw + UNKNOWN);

    // Every start takes the next sound
    auto start = [&] { return SOUND_StartPaused(root, 0); };
    CHECK(playing<SoundPlexAssignment>(start()) && heard({}));
    CHECK(playing<SoundPlexStream>(start()) && heard({"stream a/b.mul"}));
    CHECK(!voices.m_nVoices && playing<SoundPlexWave>(start()) && voices.m_nVoices == 1 && heard({}));
    CHECK(playing<SoundPlexTimeIn>(start()));
    CHECK(playing<SoundPlexEnvelope>(start())); // skips the absent one
    CHECK(playing<SoundPlexStitching>(start()) && playing<SoundPlexTimeIn>(start()));
    CHECK(list.m_counter == 0);
    CHECK(playing<SoundPlexAssignment>(start()) && list.m_counter == 1 && heard({}));
    list.m_counter = 0;
    SOUND_Update(10); // all of them end, the wave when the device is done with it
    CHECK(voices.m_nVoices == 1);
    SOUND_Update(10);
    CHECK(voices.m_nVoices == 0);
    CHECK(!SOUND_StartPaused(nullptr, 0).isSet());

    // End types 0, 2 and 3 only cancel a wave that has not been heard, the others stop it in any case
    for (int type = 0; type <= 6; ++type)
        for (bool heardAlready : {false, true}) {
            list.m_counter = 2;
            const auto handle = start();
            CHECK(playing<SoundPlexWave>(handle) && voices.m_nVoices == 1);
            if (heardAlready) SOUND_Update(0);
            handle->End(SoundTypes::EndType(type));
            const bool finishes = heardAlready && (type == 0 || type == 2 || type == 3);
            CHECK(voices.m_nVoices == (finishes ? 1u : 0u));
            SOUND_Update(10);
            SOUND_Update(10);
            CHECK(voices.m_nVoices == 0 && !*handle);
        }
    // A paused wave has not been heard yet
    list.m_counter = 2;
    const auto paused = start();
    paused->controls.flags |= 1;
    SOUND_Update(0);
    paused->End(SoundTypes::k3);
    CHECK(voices.m_nVoices == 0);
    SOUND_Update(0);
    CHECK(!*paused);
    list.m_counter = 0;
}

static void checkMarker(Marker& marker, const char* raw) {
    CHECK(marker.position.x == 10 && marker.position.z == 30 && marker.rotation.vec128[0] == 4 && marker.rotation.vec128[3] == 7);
    CHECK(marker.dword20 == 0x20202020 && !marker.soundHandles && marker.numSounds == 3 && marker.numTriggers == 4);
    CHECK(marker.soundData[0]->m_type == 8 && marker.soundData[1]->m_type == 4 && !marker.soundData[2]);
    CHECK(marker.triggers[0].actionData.Start.restartType == char(0xAA) && marker.triggers[2].actionData.End.endType == 3);
    CHECK(reinterpret_cast<const char*>(marker.triggers[1].actionData.Start.soundRefs) == raw + REFS1);
    CHECK(marker.triggers[3].actionData.SetVariable.num == 5 && marker.triggers[3].actionData.SetVariable.value == 7);

    auto* sounds = &marker;
    dtp::ADMD admd {};
    admd.m_SfxMarkerCount = 1;
    admd.m_ppSfxMarkers = &sounds;
    Level level {};
    level.admdData = &admd;
    StreamTracker[3].used = 1;
    StreamTracker[3].level = &level;
    auto listenAt = [](float x) {
        g_microphone.m_position.x = x; g_microphone.m_position.y = 20; g_microphone.m_position.z = 30;
        SFXMARKER_ProcessAllMarkers();
    };
    SFXMARKER_Create(&marker);
    listenAt(100);
    CHECK(playing<SoundPlexAssignment>(marker.soundHandles[0]) && playing<SoundPlexStream>(marker.soundHandles[1]));
    CHECK(marker.soundHandles[1]->controls3d.position[0] == 10 && marker.soundHandles[1]->controls3d.playbackType == 0x101);
    CHECK(heard({"stream a/b.mul"}));
    listenAt(100);
    CHECK(heard({}));
    listenAt(14);
    CHECK(heard({"stream a/b.mul"}) && !marker.soundHandles[2].isSet());
    listenAt(12);
    CHECK(heard({}));
    listenAt(16);
    CHECK(heard({"end 3"}));

    // Unloading stops a wave at once, since its sample goes away with the unit
    auto& counter = static_cast<Plex::ChoiceList*>(marker.soundData[0]->m_data)->m_counter;
    counter = 2;
    SFXMARKER_Start(&marker, marker.triggers[0].actionData.Start);
    CHECK(playing<SoundPlexWave>(marker.soundHandles[0]) && voices.m_nVoices == 1);
    SFXMARKER_Destroy(&marker);
    CHECK(voices.m_nVoices == 0 && !marker.soundHandles && heard({"stream a/b.mul", "end 1"}));
    SFXMARKER_Destroy(&marker);
    counter = 0;
    SOUND_Update(10);
    StreamTracker[3].used = 0;
}

static void checkValid() {
    size_t blocks = 0;
    for (int i = 0; i < 4; ++i) { // unload and reload
        if (i == 2) blocks = heapBlocks; // tables and vectors have grown by now
        CHECK(i < 3 || heapBlocks == blocks);
        SectionRecord record, again;
        CHECK(load(record, fixture()) && hasSample());
        auto* raw = reinterpret_cast<char*>(payload(record, 0));
        const std::vector<char> before(raw, raw + BYTES);
        CHECK(!native || before == fixture()[0].bytes);
        auto* root = static_cast<Plex*>(DTPDataSection::getPointer(ROOT));
        CHECK(root == record.get(0)->wrapped() && (reinterpret_cast<char*>(root) == raw) == !native);
        {
            NativeSoundRoot converted;
            NativeSounds sounds;
            CHECK(converted.convert(record, payload(record, 0)));
            auto marker = convertSfxMarker(record, payload(record, 2) + AT, sounds);
            CHECK(marker && (!native || marker->marker.soundData[0] == root)); // refers to the resource itself
            checkTree(converted.get(), raw);
            CHECK(!std::memcmp(before.data(), raw, BYTES)); // neither conversion nor use writes to it
            const auto* markerRaw = reinterpret_cast<char*>(payload(record, 2));
            checkMarker(marker->marker, markerRaw);
            Plex* plex = root;
            CHECK(sounds.convert(record, 0, plex) && !plex);
            CHECK(!sounds.convert(record, reinterpret_cast<uintptr_t>(&before), plex)); // memory of nobody
            if (native) CHECK(!std::memcmp(fixture()[2].bytes.data(), markerRaw, MARKERBYTES));
        }
        checkTree(root, raw);
        if (!native) checkMarker(*reinterpret_cast<Marker*>(payload(record, 2) + AT), reinterpret_cast<char*>(payload(record, 2)));
        if (native) CHECK(!std::memcmp(before.data(), raw, BYTES));

        // A second owner keeps the converted sound
        CHECK(load(again, fixture()) && !again.get(0)->fresh);
        record.clear();
        CHECK(DTPDataSection::getPointer(ROOT) == root && hasSample());
        checkTree(root, raw);
        again.clear();
        CHECK(!DTPDataSection::getPointer(ROOT) && !dtpHandler.GetResolveBasePointer(ROOT) && !hasSample());
        CHECK(!waveHandler.WaveFind(WAVE) && waveHandler.FindResource(5000) == UINT32_MAX);
        waveHandler.ReleaseResource(WAVE); // unknown ids are ignored
        waveHandler.ReleaseResource(5000);
    }
}

static void unlink(Part& p, uint32_t site) {
    auto& f = p.fixups[0];
    for (size_t i = 0; i < f.size(); i += 2) if (f[i] == site) { f.erase(f.begin() + i, f.begin() + i + 2); return; }
    CHECK(false);
}
static void move(Part& p, uint32_t site, uint32_t offset) { unlink(p, site); p.local(site, offset); }

static int malformed;
static void check(uint32_t section, bool valid, const std::function<void(Part&)>& change) {
    auto parts = fixture();
    change(parts[section]);
    SectionRecord record;
    const bool loaded = load(record, parts);
    CHECK(loaded == (valid || section != 0 || !native)); // x86 uses the payload unchecked
    if (loaded) {
        NativeSoundRoot root;
        NativeSounds sounds;
        CHECK(root.convert(record, payload(record, 0)) == (valid || section != 0));
        if (section) CHECK(!!convertSfxMarker(record, payload(record, 2) + AT, sounds) == valid);
    }
    record.clear();
    CHECK(!DTPDataSection::getPointer(ROOT) && !hasSample());
    malformed += !valid;
}

// The list of sounds of a cinematic
static void cues() {
    enum : uint32_t { LISTID = 103, PLEX = 0x90, DATA = 0x98, TEXTNAME = 0xAC, SIZE = 0xB4 };
    auto list = [] {
        Part p{7, LISTID, std::vector<char>(SIZE)};
        // kind | frame, instance, bone, and more. Rows are not in the order of their frames
        put(p, 0x10, {0x2000 | 90u << 16, 500, 0x1FFFF, 0x1D0100, 0});
        put(p, 0x24, {0x3001 | 5u << 16, 501, 0x1FFFF, 7, 8, 9});  // an effect
        put(p, 0x3C, {0x1001 | 6u << 16, 501, 0x1FFFF, 7});
        put(p, 0x4C, {0x2000 | 30u << 16, 502, 0x1FFFF, 0, 0});
        put(p, 0x60, {0x2004 | 1u << 16, 503, 0x1FFFF, 0, 0});     // off
        put(p, 0x74, {0x2400 | 1u << 16, 503, 0x1FFFF, 0, 0});     // of a variant
        p.put(0x88, 0xFFFF);
        for (uint32_t site : {0x20u, 0x5Cu, 0x70u, 0x84u}) p.local(site, PLEX);
        p.put(PLEX, 4);
        p.local(PLEX + 4, DATA);
        put(p, DATA, {0, 0, 0, 0, 5193u << 16});
        p.local(DATA, TEXTNAME);
        std::memcpy(&p.bytes[TEXTNAME], "vo/a", 5);
        return p;
    };
    static SectionRecord record; // used by the sounds
    auto read = [&](CinematicCues& c, Part p, uint32_t size = SIZE) {
        record.clear();
        CHECK(load(record, {p}));
        return c.Read(record, payload(record, 0), size);
    };
    {
        CinematicCues c;
        CHECK(read(c, list()) && c.Count() == 2 && c.others == 2);
        CHECK(!c.Next(29));
        const CinematicCue* cue = c.Next(31); // some frames can be skipped
        CHECK(cue && cue->frame == 30 && cue->object == 502 && !cue->isInPlace && cue->sound->m_type == 4);
        CHECK(static_cast<Plex::Stream*>(cue->sound->m_data)->stringIndex12 == 5193);
        CHECK(!c.Next(31) && !c.Next(89));
        cue = c.Next(90);
        CHECK(cue && cue->object == 500 && cue->isInPlace && !c.Next(9999));
        events.clear();
        CHECK(playing<SoundPlexStream>(SOUND_StartPaused(cue->sound, 0)) && heard({"stream vo/a"}));
        SOUND_Update(0);
    }
    {   // An effect that calls a function of an object: a call, a resource with another call, and one with the native script
        enum : uint32_t { CALL = 0xC0, INNER = 104, NATIVE = 105, NAMED = 0x20, AT = 0x30 };
        auto parts = [&] {
            Part p = list(), inner{7, INNER, std::vector<char>(0x60)}, last{7, NATIVE, std::vector<char>(0x40)};
            p.bytes.resize(CALL + 0x50);
            p.put(0x30, 0x72'0048);
            p.local(0x34, CALL);
            p.put(CALL, 0x01020EEF), p.local(CALL + 4, CALL + 0x10);
            p.byId(CALL + 0x10, 7, INNER), p.local(CALL + 0x14, CALL + 0x20);
            p.put(CALL + 0x20, 0x09080DE8), p.local(CALL + 0x24, CALL + 0x30);
            p.put(CALL + 0x30, 0x220F), p.local(CALL + 0x34, CALL + 0x40);
            p.put(CALL + 0x40, 0x5174);
            inner.put(0x1C, 0x01020538), inner.local(NAMED, AT);
            inner.byId(AT, 7, NATIVE), inner.put(AT + 8, 1), inner.local(AT + 12, 0x48);
            inner.put(0x48, 0x08050546), inner.local(0x4C, 0x58);
            inner.put(0x58, 0x1A6);
            last.put(0x1C, 0x02020538), last.local(NAMED, AT);
            last.put(AT, 0x1003);
            return std::vector<Part>{p, inner, last};
        };
        auto called = [](const std::vector<Part>& all, CinematicCues& c) {
            record.clear();
            CHECK(load(record, all));
            const bool good = c.Read(record, payload(record, 0), uint32_t(all[0].bytes.size()));
            return good && c.Count() == 3 && c.others == 1;
        };
        CinematicCues c;
        CHECK(called(parts(), c));
        const CinematicCue* cue = c.Next(5);
        CHECK(cue && cue->frame == 5 && !cue->sound && cue->object == 0x5174 && cue->script == 0x1003 && cue->function == 0x1A6);
        CHECK(!c.Next(29) && c.Next(30)->sound);
        // Anything else stays an effect that is reported, and the sounds are still there
        auto skipped = [&](auto change) {
            auto all = parts();
            change(all);
            return !called(all, c) && c.Count() == 2 && c.others == 2;
        };
        CHECK(skipped([](auto& a) { a[0].put(0x30, 0x72004B); }));                   // of another type
        CHECK(skipped([](auto& a) { a[0].put(CALL, 0x05020EEF); }));                 // no call
        CHECK(skipped([](auto& a) { move(a[0], 0x34, CALL + 0x4C); }));              // outside
        CHECK(skipped([](auto& a) { move(a[0], CALL + 0x34, CALL + 0x50); }));
        CHECK(skipped([](auto& a) { a[1].put(AT + 8, 0x10000); }));
        CHECK(skipped([](auto& a) { a[1].put(AT, 9999); }));                         // not loaded
        CHECK(skipped([](auto& a) { a[2].put(0x1C, 0x01020538), a[2].byId(AT, 7, NATIVE); })); // endless
        if (native) // x86 uses the payload unchecked
            CHECK(skipped([](auto& a) { a[2].bytes.resize(0x20), a[2].fixups[0].clear(); }));
        CHECK(called(parts(), c));
        cue = c.Next(5);
        CHECK(cue && cue->actor == 501 && !cue->position && !cue->rotation && !cue->positionFrom);

        // A teleport: its position and rotation are calls as well, and that position can have one of its own
        enum : uint32_t { ARGS = CALL + 0x50, MORE = CALL + 0x68, GROUND = 106, CAMERA = 107, ANGLES = 108 };
        auto teleport = [&] {
            auto all = parts();
            Part& p = all[0];
            p.bytes.resize(CALL + 0xB0);
            p.put(CALL + 0x18, 2), p.local(CALL + 0x1C, ARGS);
            p.put(ARGS, 0x010707EE), p.local(ARGS + 4, MORE);
            p.put(ARGS + 12, 0x0101056B), p.local(ARGS + 16, MORE + 0x20);
            p.byId(MORE, 7, GROUND), p.put(MORE + 8, 1), p.local(MORE + 12, MORE + 0x10);
            p.put(MORE + 0x10, 0x010707EE), p.local(MORE + 0x14, MORE + 0x30);
            p.byId(MORE + 0x20, 7, ANGLES);
            p.byId(MORE + 0x30, 7, CAMERA);
            for (uint32_t id : {GROUND, CAMERA, ANGLES}) {
                Part value{7, id, std::vector<char>(0x40)};
                value.put(0x1C, 0x02070538), value.local(NAMED, AT), value.put(AT, 0x2000 + id);
                all.push_back(value);
            }
            return all;
        };
        CHECK(called(teleport(), c));
        cue = c.Next(5);
        CHECK(cue && cue->script == 0x1003 && cue->object == 0x5174 && cue->actor == 501);
        CHECK(cue->position == 0x2000 + GROUND && cue->positionFrom == 0x2000 + CAMERA && cue->rotation == 0x2000 + ANGLES);
        auto lost = [&](auto change) {
            auto all = teleport();
            change(all);
            return !called(all, c) && c.Count() == 2 && c.others == 2;
        };
        CHECK(lost([](auto& a) { a[0].put(MORE + 8, 0x10000); }));
        CHECK(lost([](auto& a) { a[0].put(MORE + 0x20, 9999); }));                     // not loaded
        CHECK(lost([](auto& a) { move(a[0], MORE + 0x14, MORE); }));                   // its own argument
        CHECK(called(parts(), c)); // frees the last one
    }
    auto empty = list();
    empty.put(0x10, 0xFFFF);
    CinematicCues c;
    CHECK(read(c, empty) && !c.Count() && !c.others && !c.Next(9999));
    CHECK(!read(c, list(), 0x88) && !read(c, list(), 0x80) && !read(c, list(), 0x10) && !read(c, list(), 0)); // no end
    auto far = list(), small = list();
    far.fixups[0].clear(), far.local(PLEX + 4, DATA), far.local(DATA, TEXTNAME), far.local(0x20, SIZE - 4);
    CHECK(!read(c, far));
    small.put(0x10, 0x1000 | 90u << 16); // a sound without one
    CHECK(!read(c, small));
    auto none = list();
    none.fixups[0].clear(), none.local(PLEX + 4, DATA), none.local(DATA, TEXTNAME);
    CHECK(read(c, none) && !c.Count());
    CHECK(read(c, empty)); // frees the last one that the sounds are from
}

// One of several sounds, by the surface. The last condition is the end of the section, with only two bytes
static void selector() {
    constexpr uint32_t ID = 104, DATA = 0x10, CHOICES = 0x20, CONDITIONS = 0x40, BYTES = CONDITIONS + 0x12;
    auto parts = [](auto change) {
        Part p{7, ID, std::vector<char>(BYTES)};
        p.resourceType = 13;
        p.put(0, 7);
        p.local(4, DATA);
        put(p, DATA, {0, 0, 300, 2, 301, 0, 0, 302, 0, 0});
        p.local(CHOICES + 4, CONDITIONS + 0x10);
        p.local(CHOICES + 0x10, CONDITIONS);
        p.bytes[CONDITIONS] = 3, p.bytes[CONDITIONS + 0x10] = 7;
        change(p);
        return std::vector<Part>{p};
    };
    {
        SectionRecord record;
        CHECK(load(record, parts([](Part&) {})));
        const auto* plex = static_cast<Plex*>(DTPDataSection::getPointer(ID));
        CHECK(plex && plex->m_type == Plex::SoundPlexSelector_Selector);
        const auto& choice = *static_cast<Plex::Selector*>(plex->m_data);
        CHECK(choice.m_numChoices == 2 && choice.Find(7) == 301 && choice.Find(3) == 302 && choice.Find(0) == 300);
    }
#ifdef ICARUS_NATIVE_RESOURCES
    auto bad = [&](auto change) { SectionRecord record; CHECK(!load(record, parts(change))); };
    bad([](Part& p) { p.put(DATA + 0xC, 5000); });
    bad([](Part& p) { unlink(p, CHOICES + 4); });
    bad([](Part& p) { p.bytes.resize(CONDITIONS + 0x10); });
#endif
}

int main() {
    SOUND_Init();
    selector();
    cues();
    checkValid();

    auto good = [](auto change) { check(0, true, change); };
    auto bad = [](auto change) { check(0, false, change); };
    good([](Part& p) { unlink(p, nodeAt(kWave) + 4); });                        // the engine skips it
    good([](Part& p) { p.put(nodeAt(kStitching), 99); });                       // unknown types are kept
    good([](Part& p) { p.put(LIST, 0); unlink(p, LIST + 4); });                 // empty list
    good([](Part& p) { p.put(LIST, 1); p.put(LIST + 0x10, 5); });               // counter is not used
    bad([](Part& p) { p.put(0, UINT32_MAX); });                                 // type
    bad([](Part& p) { p.local(0, 0); });
    bad([](Part& p) { unlink(p, 4); });                                         // no data
    bad([](Part& p) { unlink(p, 4); p.put(4, LIST); });                         // offset without a relocation
    bad([](Part& p) { move(p, 4, BYTES - 0x10); });
    bad([](Part& p) { p.put(LIST, 5000); });
    bad([](Part& p) { p.put(LIST + 0x10, 8); });                                // counter
    bad([](Part& p) { unlink(p, LIST + 4); });                                  // table
    bad([](Part& p) { unlink(p, LIST + 4); p.put(LIST + 4, TABLE); });
    bad([](Part& p) { unlink(p, TABLE); p.put(TABLE, nodeAt(kSilence)); });
    bad([](Part& p) { move(p, TABLE, nodeAt(kSilence) + 2); });                 // unaligned node
    bad([](Part& p) { move(p, TABLE, BYTES - 4); });
    bad([](Part& p) { move(p, TABLE + 4, 0); });                                // the list contains itself
    bad([](Part& p) { move(p, ASSIGNMENT, nodeAt(kAssignment)); });
    bad([](Part& p) { move(p, ENVELOPE, nodeAt(kEnvelope)); });
    bad([](Part& p) { unlink(p, ASSIGNMENT); p.put(ASSIGNMENT, nodeAt(kSilence)); });
    for (auto i : {kSilence, kAssignment, kReference, kStream, kEnvelope})      // required data
        bad([i](Part& p) { unlink(p, nodeAt(i) + 4); });
    bad([](Part& p) { move(p, nodeAt(kStream) + 4, BYTES - 0x10); });
    bad([](Part& p) { unlink(p, STREAM); p.put(STREAM, NAME); });
    bad([](Part& p) { p.bytes.resize(NAME + 7); });                             // endless name
    bad([](Part& p) {                                                           // too deep
        const auto first = uint32_t(p.bytes.size());
        p.bytes.resize(first + 1000 * 12);
        for (uint32_t i = 0; i < 1000; ++i) {
            const uint32_t at = first + i * 12;
            p.put(at, i == 999 ? 3 : 5);
            if (i == 999) break;
            p.local(at + 4, at + 8);
            p.local(at + 8, at + 12);
        }
        move(p, TABLE, first);
    });

    auto marker = [](bool valid, auto change) { check(2, valid, change); };
    marker(true, [](Part& p) { put(p, AT + 0x2C, {0, 0}); unlink(p, AT + 0x28); unlink(p, AT + 0x38); });
    marker(false, [](Part& p) { p.bytes.resize(AT + 0x38); for (auto& f : p.fixups) f.clear(); });
    marker(false, [](Part& p) { p.put(AT + 0x2C, 5000); });
    marker(false, [](Part& p) { p.put(AT + 0x30, 5000); });
    marker(false, [](Part& p) { p.put(AT + 0x2C, 1); });                        // trigger names sound 1
    marker(false, [](Part& p) { p.put(REFS2, 3); });
    marker(false, [](Part& p) { unlink(p, AT + 0x28); });
    marker(false, [](Part& p) { unlink(p, AT + 0x28); p.put(AT + 0x28, SOUNDS); });
    marker(false, [](Part& p) { unlink(p, AT + 0x38); p.put(AT + 0x38, TRIGGERS); });
    marker(false, [](Part& p) { p.fixups[1].clear(); p.put(SOUNDS + 4, 1); });
    marker(false, [](Part& p) { p.fixups[1].clear(); p.local(SOUNDS + 4, MARKERBYTES - 4); });
    marker(false, [](Part& p) { move(p, AT + 0x38, TRIGGERS + 2); });
    marker(false, [](Part& p) { unlink(p, triggerAt(0) + 0x14); });
    marker(false, [](Part& p) { unlink(p, triggerAt(2) + 0x14); p.put(triggerAt(2) + 0x14, REFS2); });
    marker(false, [](Part& p) { p.put(triggerAt(2) + 0x10, 3); unlink(p, triggerAt(2) + 0x14); p.put(triggerAt(2) + 0x14, REFS2); }); // empty list
    marker(false, [](Part& p) { p.put(triggerAt(2) + 0x10, 2u << 16); });       // list leaves the section

    localstr_set_language(language_default, language_default);
    for (int i = 0; i < 2; ++i) {
        CHECK(localstr_get_count() == 4 && !std::strcmp(localstr_get(0), "zero") && !localstr_get(1));
        CHECK(!std::strcmp(localstr_get(2), "two") && !std::strcmp(localstr_get(3), "three") && !*localstr_get(4));
        localstr_reload();
    }
    // A language keeps the renderer's bits, or sections for DX9 load too.
    CHECK(languageMask == 0x80000001);
    localstr_set_language(language_french, language_default);
    CHECK(languageMask == (0x80000000 | 1u << language_french));
    languageMask = 0x40000001;
    localstr_set_language(language_english, language_french);
    CHECK(languageMask == (0x40000000 | 1u << language_french));
    localstr_set_language(language_english, language_default);
    std::printf("%zu-bit sound conversion passed, %d malformed cases\n", sizeof(void*) * 8, malformed);
}
