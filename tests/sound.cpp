#include "render.h"
#include "heap.h"
#include "cdcFile/FileHelpers.h"
#include "cdcFile/HackFileSystem.h"
#include "cdcLocale/localstr.h"
#include "cdcResource/DTPDataSection.h"
#include "cdcResource/Specialisation.h"
#include "cdcResource/WaveSection.h"
#include "cdcSound/SoundRooms.h"
#include "cdcSound/CinematicCues.h"
#include "cdcSound/Microphone.h"
#include "cdcSound/SfxMarkerConvert.h"
#include "cdcSound/Sound.h"
#include "cdcSound/SoundComponent.h"
#include "cdcSound/SoundConvert.h"
#include "cdcSound/SoundGroups.h"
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
#include <algorithm>
#include <cmath>
#include <functional>
#include <string>
#include <utility>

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
constexpr uint32_t LIST = 0x08, NODES = 0x20, TABLE = 0x60, SILENCE = 0x80, WAVEDATA = 0x88,
                   REFERENCE = 0x8C, STREAM = 0x90, ENVELOPE = 0xA4, UNKNOWN = 0xA8, MIX = 0xF8, STITCHING = 0xC4,
                   PARTS = 0xD0, POINTS = 0xE0, NAME = 0x144, BYTES = 0x14C;
enum Node { kSilence, kAssignment, kStream, kWave, kReference, kEnvelope, kStitching };
constexpr uint32_t nodeAt(uint32_t i) { return NODES + i * 8; }
// Section 2: a marker with four triggers
constexpr uint32_t AT = 0x10, SOUNDS = 0x50, TRIGGERS = 0x5C, REFS0 = 0xBC, REFS1 = 0xC4, REFS2 = 0xD0, MARKERBYTES = 0xD4;
constexpr uint32_t triggerAt(uint32_t i) { return TRIGGERS + i * 0x18; }

static bool near(float a, float b) { return std::fabs(a - b) < 1e-4f; }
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
    const uint32_t types[] = {0, 5, 4, 3, 1, 6, 16}, data[] = {SILENCE, MIX, STREAM, WAVEDATA, REFERENCE, ENVELOPE, STITCHING};
    for (uint32_t i = 0; i < 7; ++i) {
        p.put(nodeAt(i), types[i]);
        p.local(nodeAt(i) + 4, data[i]);
    }
    const uint32_t order[] = {kAssignment, kStream, kWave, kReference, 0, kEnvelope, kStitching, kSilence};
    for (uint32_t i = 0; i < 8; ++i)
        if (i != 4) p.local(TABLE + i * 4, nodeAt(order[i]));
    p.byId(TABLE + 4 * 4, 7, 999); // absent
    p.put(SILENCE, real(2.5f));
    p.put(WAVEDATA, WAVE);
    p.put(REFERENCE, REFERENCED);
    put(p, STREAM, {0, 0x55060504, 0x0B0A0908, 0x0F0E0D0C, 0x13121110});
    p.local(STREAM, NAME);
    p.local(ENVELOPE, nodeAt(kSilence));
    put(p, UNKNOWN, {0x11, 0x22});
    put(p, MIX, {0, 0, 0, real(.5f), 0, real(-3), 0, real(.25f), 0, 0, 0, 1, 2, 3, 4, 5, 6, 12, 0x00280103, 0});
    p.local(MIX, nodeAt(kSilence));
    put(p, STITCHING, {0, 1, 0xAAAAAA07});
    p.local(STITCHING, PARTS);
    put(p, PARTS, {WAVE, real(.06f), 0, 2});
    p.local(PARTS + 8, POINTS);
    put(p, POINTS, {real(.25f), real(.125f), WAVE, real(.5f), real(.125f), WAVE + 1});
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

// The sounds of an object, with a wave that plays until the second update
static void checkComponent(Plex* wave) {
    int16_t marker = 0;
    uint32_t asked = 0;
    const SoundComponent::Place place = [&](int16_t m) { marker = m; asked++; return Vector{1, 2, 3, 1}; };
    auto silence = [] { SOUND_Update(10); SOUND_Update(10); CHECK(voices.m_nVoices == 0); };
    {
        SoundComponent sounds;
        sounds.Play(nullptr, 0, true, place);
        CHECK(!asked && !voices.m_nVoices);
        sounds.Play(wave, -7, false, place); // stays where it began
        CHECK(voices.m_nVoices == 1 && marker == -7 && asked == 1);
        sounds.Update(place);
        CHECK(asked == 1);
        sounds.Play(wave, 4, true, place);
        sounds.Update(place);
        CHECK(voices.m_nVoices == 2 && marker == 4 && asked == 3);
    }
    CHECK(voices.m_nVoices == 1); // what follows ends with the object
    silence();
    for (uint16_t whileEnding = 0; whileEnding < 4; whileEnding++) {
        const dtp::ObjectBaseData::SoundHandle list[] = {{nullptr, 0, 0, 0}, {wave, 0xFFFE, uint16_t(0x100 | whileEnding), 0}};
        SoundComponent sounds;
        sounds.End(1, 6); // was never started
        sounds.Start(nullptr, 2, 1, place);
        sounds.Start(list, 2, 2, place);
        sounds.Start(list, 2, 255, place);
        sounds.Start(list, 2, 0, place);
        CHECK(!voices.m_nVoices);
        sounds.Start(list, 2, 1, place);
        sounds.Start(list, 2, 1, place); // plays already
        CHECK(voices.m_nVoices == 1 && marker == -2);
        sounds.End(1, 7); // no such type
        SOUND_Update(0);
        sounds.End(1, 0); // plays to its end
        CHECK(voices.m_nVoices == 1);
        asked = 0;
        sounds.Start(list, 2, 1, place);
        CHECK(asked == (whileEnding < 3 ? 1u : 0u) && voices.m_nVoices == (whileEnding == 1 || whileEnding == 2 ? 2u : 1u));
        sounds.End(1, 6);
        CHECK(voices.m_nVoices == (whileEnding == 1 || whileEnding == 2 ? 1u : 0u));
        silence();
        sounds.Start(list, 2, 1, place); // again, after it was over
        CHECK(voices.m_nVoices == 1);
        sounds.End(1, 6);
        silence();
    }
}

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
    const auto& assignment = *static_cast<Plex::Assignment*>(sounds[0]->m_data);
    CHECK(assignment.m_volume == .5f && !assignment.m_volumeVariation && !assignment.m_delay && !assignment.m_delayVariation);
    CHECK(assignment.m_pitch == -3 && assignment.m_reverb == .25f && assignment.m_group == 12 && assignment.m_maxInstances == 3 && assignment.m_flags == 0x28);
    const auto& stitching = *static_cast<Plex::Stitching*>(sounds[6]->m_data);
    CHECK(sounds[6]->m_type == 16 && stitching.m_numParts == 1 && stitching.m_priority == 7);
    const auto& part = stitching.m_parts[0];
    CHECK(part.m_wave == WAVE && part.m_delay == .06f && part.m_numPoints == 2);
    CHECK(part.m_points[0].m_time == .25f && part.m_points[0].m_window == .125f && part.m_points[1].m_wave == WAVE + 1);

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
    CHECK(voices.m_nVoices == 2); // of the wave and of the stitching, which begins with the first update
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
    checkComponent(sounds[2]);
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
    CHECK(voices.m_nVoices == 0 && !marker.soundHandles && heard({"stream a/b.mul", "end 6"}));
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

// A handle forgets a sound that is over as soon as it is asked, and there is none for one that never began
static bool isOver(const SoundHandle& handle) { return !handle.isSet() || !*handle; }

// Sounds whose end begins on the sample where the repeated part stops, such as automatic fire
static void stitching() {
    struct Clock : AudioDevice {
        struct Sound : AudioSound {
            bool CanRelease() const override { return true; }
            uint64_t GetMixLength() const override { return 46080; } // .96 s
        };
        struct Channel : AudioChannel {
            Clock& device;
            uint64_t start = 0, stop = 0;
            float volume = -1, pitch = -1;
            bool paused = true, audible = false;
            AudioChannelEvents* events = nullptr;
            explicit Channel(Clock& d) : device(d) { d.all.push_back(this); }
            ~Channel() override { *std::find(device.all.begin(), device.all.end(), this) = nullptr; }
            void SetEvents(AudioChannelEvents* e) override { events = e; }
            void SetPaused(bool p) override { paused = p; }
            bool IsPaused() const override { return paused; }
            bool IsVirtual() const override { return false; }
            void StartAt(uint64_t at) override { start = at; }
            void StopAt(uint64_t at) override { stop = at; }
            void SetVolume(float v) override { volume = v; }
            void SetSpeakerMix(float, float, float, float, float, float, float, float) override {}
            void SetPositional(bool) override {}
            void SetPosition(float, float, float) override {}
            void SetOcclusion(float, float) override {}
            void SetPitch(float p) override { pitch = p; }
            void SetReverb(bool on) override { audible = on; }
            bool GetTime(uint32_t&, uint32_t&) const override { return false; }
        };
        std::vector<Channel*> all; // null for those that are gone
        uint64_t now = 100000, step = 800;
        std::unique_ptr<AudioSound> CreateSound(const AudioSoundDesc&) override { return std::make_unique<Sound>(); }
        std::unique_ptr<AudioChannel> Play(AudioSound* s) override { return s ? std::make_unique<Channel>(*this) : nullptr; }
        void PlayOnce(AudioSound*) override {}
        uint64_t GetNextMixClock() const override { return now + 2048; }
        void SetReverb(const AudioReverb&) override {}
        void Update() override {
            now += step;
            for (size_t i = 0; i < all.size(); i++)
                if (all[i] && all[i]->stop && all[i]->stop <= now) all[i]->events->OnEnd();
        }
    } device;
    AudioDevice* const before = std::exchange(gAudioDevice, &device);

    std::vector<Plex::Stitching::Point> points;
    for (int i = 0; i < 9; i++) points.push_back({.06f + .12f * i, .06f, WAVE});
    using S = SoundPlexStitching;
    auto is = [](S::Switch to, int point, uint64_t at) { return to.point == point && to.at == at; };
    CHECK(is(S::FindSwitch(points, 1000, 46080, 0, 900), 0, 1000 + 2880));
    CHECK(is(S::FindSwitch(points, 1000, 46080, 5759, 900), 0, 1000 + 2880) && is(S::FindSwitch(points, 1000, 46080, 5760, 900), 1, 1000 + 8640));
    CHECK(is(S::FindSwitch(points, 1000, 46080, 2 * 46080 + 100, 900), 0, 1000 + 2 * 46080 + 2880)); // the third round
    CHECK(is(S::FindSwitch(points, 1000, 46080, 46000, 900), 7, 1000 + 43200)); // its time is over, but it has not been mixed
    CHECK(is(S::FindSwitch(points, 1000, 46080, 46000, 47000), 8, 1000 + 48960)); // it has been mixed
    CHECK(is(S::FindSwitch({{.06f, .06f, 1}, {.18f, .9f, 2}}, 0, 46080, 40000, 40000), 0, 46080 + 2880)); // the next is in another round
    CHECK(is(S::FindSwitch({{.06f, .06f, 1}}, 1000, 46080, 10000, 900), -1, 11000) && is(S::FindSwitch({}, 1000, 46080, 0, 900), -1, 1000));
    CHECK(is(S::FindSwitch({{.06f, .06f, 1}}, 0, 0, 0, 3000), -1, 3000)); // does not repeat, and too late
    CHECK(is(S::FindSwitch({{.035f, .035f, 1}, {.105f, .035f, 2}}, 1000, 46080, 1690, 2691), 1, 6039)); // the step between two points is cut off: 3359, not 3360
    CHECK(is(S::FindSwitch({{0, .1f, 1}}, 1000, 6978, 0, 1000 + 2 * 6978), -1, 1000 + 2 * 6978)); // the very end still belongs to a round
    S::FindSwitch({{NAN, NAN, 1}, {1e30f, 1, 2}, {-1e30f, 1, 2}}, 1000, 0, 5000, 7000); // returns

    SectionRecord record;
    CHECK(load(record, fixture()) && hasSample());
    const Plex::Stitching::Part part{WAVE, .06f, points.data(), uint32_t(points.size())};
    Plex::Stitching data{&part, 1, 5};
    Plex sound{Plex::SoundPlexSelector_Stitching, &data};
    Plex::Assignment quieter{&sound, 0, 0, .6f, 0, 7, 0, .5f};
    Plex top{Plex::SoundPlexSelector_Assignment, &quieter};
    for (int rate : {30, 60, 144})
        for (int frames = 1; frames < 3 * rate; frames++) { // the trigger is held for so long
            const float held = frames / float(rate), left = std::fmod(held, .12f);
            if (left < .001f || left > .119f) continue;
            device.all.clear();
            device.step = 48000 / rate;
            const auto handle = SOUND_StartPaused(&top, 0);
            const uint64_t start = device.now + 2048 + 2880;
            for (int i = 0; i < frames; i++) SOUND_Update(1.f / rate);
            CHECK(device.all.size() == 1 && device.all[0]->start == start && !device.all[0]->stop && !device.all[0]->paused && near(device.all[0]->volume, .6f));
            handle->End(SoundTypes::k4);
            SOUND_Update(1.f / rate);
            // As many shots are heard as were fired, without a gap before the end
            const uint64_t shots = uint64_t(held / .12f) + 1;
            CHECK(device.all.size() == 2 && device.all[1] && device.all[1]->start == start + 2880 + (shots - 1) * 5760);
            CHECK(!device.all[0] || device.all[0]->stop == device.all[1]->start);
            CHECK(near(device.all[1]->volume, .6f) && !device.all[1]->paused && !device.all[1]->stop);
            handle->End(SoundTypes::k4); // changes nothing
            for (int i = 0; i < rate; i++) SOUND_Update(1.f / rate);
            CHECK(!device.all[0] && device.all[1] && device.all.size() == 2 && *handle);
            device.all[1]->events->OnEnd();
            SOUND_Update(0);
            CHECK(!voices.m_nVoices && isOver(handle));
        }
    for (int type = 0; type <= 6; type++) {
        // Before it is heard, 0, 2 and 3 cancel it. Otherwise there is at least one shot, except with 6
        for (bool begun : {false, true}) {
            device.all.clear();
            const auto handle = SOUND_StartPaused(&top, 0);
            if (begun) SOUND_Update(.01f);
            handle->End(SoundTypes::EndType(type));
            CHECK(type != 6 || !voices.m_nVoices);
            SOUND_Update(.01f);
            const bool silent = type == 6 || (!begun && (type == 0 || type == 2 || type == 3));
            CHECK(voices.m_nVoices == (silent ? 0u : 2u) && isOver(handle) == silent);
            if (!silent) handle->End(SoundTypes::k6); // also while it ends
            CHECK(!voices.m_nVoices);
            SOUND_Update(0);
            CHECK(isOver(handle));
        }
    }
    // What the data lacks: points, parts and the wave
    const Plex::Stitching::Part bare{WAVE, 0, nullptr, 0}, absent{9999, 0, nullptr, 0};
    data = {&bare, 1, 5};
    device.all.clear();
    const auto handle = SOUND_StartPaused(&sound, 0);
    SOUND_Update(.01f);
    handle->End(SoundTypes::k4);
    SOUND_Update(.01f);
    CHECK(device.all.size() == 1 && device.all[0] && device.all[0]->stop);
    for (int i = 0; i < 9; i++) SOUND_Update(.01f);
    CHECK(!voices.m_nVoices && isOver(handle));
    for (const Plex::Stitching& nothing : {Plex::Stitching{&absent, 1, 5}, Plex::Stitching{nullptr, 0, 5}}) {
        data = nothing;
        const auto none = SOUND_StartPaused(&sound, 0);
        SOUND_Update(0), SOUND_Update(0);
        CHECK(isOver(none) && !voices.m_nVoices);
    }
    // Volumes multiply, and one that varies stays as it began
    Plex::Assignment outer{&top, 0, 0, .5f, .1f, 5, 0, .5f};
    Plex outermost{Plex::SoundPlexSelector_Assignment, &outer};
    data = {&part, 1, 5};
    for (int i = 0; i < 50; i++) {
        device.all.clear();
        const auto varied = SOUND_StartPaused(&outermost, 0);
        SOUND_Update(.01f);
        const float volume = device.all[0]->volume;
        CHECK(near(device.all[0]->pitch, 2) && device.all[0]->audible); // pitches add up
        CHECK(volume > .6f * .4f - 1e-4f && volume < .6f * .6f + 1e-4f);
        varied->controls.volume = .5f;
        SOUND_Update(.01f), SOUND_Update(.01f);
        CHECK(near(device.all[0]->volume, volume * .5f));
        varied->End(SoundTypes::k6);
        SOUND_Update(0);
    }
    record.clear();
    gAudioDevice = before;
}

// The table of groups: 0 is above all, 1 and 2 are for effects, 3 and 4 for music, 5 and 6 for voices. 7 is in 1, and 8 in 7
// Two rooms with a small one for the door between them, and one without a way in. They are boxes along the axes
static void rooms() {
    constexpr uint32_t ROOMS = 0x10, PLANES = ROOMS + 4 * 0x50, PORTALS = PLANES + 4 * 0x60, POLYGONS = PORTALS + 4 * 0x40, END = POLYGONS + 4 * 0x40, UNIT = 9;
    struct Box { int32_t id; float from[3], to[3]; uint32_t numPortals, firstPortal; };
    constexpr Box boxes[] {{1, {0, 0, 0}, {100, 100, 100}, 1, 0}, {7, {100, 40, 0}, {110, 60, 100}, 2, 1}, {-1, {110, 0, 0}, {200, 200, 100}, 1, 3}, {3, {1000, 0, 0}, {1100, 100, 100}, 0, 0}};
    const auto table = [&] {
        Part p{7, ROOT, std::vector<char>(END)};
        p.put(0, 4), p.local(4, ROOMS);
        for (uint32_t i = 0; i < 4; i++) {
            const Box& box = boxes[i];
            const uint32_t at = ROOMS + i * 0x50, planes = PLANES + i * 0x60;
            put(p, at, {uint32_t(box.id), real(1)});
            p.local(at + 0x38, planes), p.put(at + 0x3C, box.numPortals);
            if (box.numPortals) p.local(at + 0x40, PORTALS + box.firstPortal * 0x40);
            for (uint32_t k = 0; k < 3; k++) {
                p.put(planes + k * 0x10 + k * 4, real(1)), p.put(planes + k * 0x10 + 0xC, real(-box.to[k]));
                p.put(planes + (k + 3) * 0x10 + k * 4, real(-1)), p.put(planes + (k + 3) * 0x10 + 0xC, real(box.from[k]));
            }
        }
        const uint32_t to[] {1, 0, 2, 1};
        const float x[] {100, 100, 110, 110};
        for (uint32_t i = 0; i < 4; i++) {
            const uint32_t at = PORTALS + i * 0x40, polygon = POLYGONS + i * 0x40;
            put(p, at + 0x10, {real(x[i]), real(50), real(50)});
            p.put(at + 0x20, 4), p.local(at + 0x24, polygon), p.local(at + 0x30, ROOMS + to[i] * 0x50);
            put(p, polygon, {real(x[i]), real(40), 0, 0, real(x[i]), real(60), 0, 0, real(x[i]), real(60), real(100), 0, real(x[i]), real(40), real(100), 0});
        }
        return p;
    };
    SoundRooms r;
    SoundDistances d;
    d.nearest = 0, d.closing = 100;
    SectionRecord record;
    auto loads = [&](const Part& p) { record.clear(); CHECK(load(record, {p})); return r.Load(&record, payload(record, 0), UNIT); };
    const Vector3 listener {50, 50, 50};
    auto is = [&](const Vector3& sound, float distance, float x, float y, float radius = 1000) {
        const auto heard = r.Hear(listener, sound, radius, d);
        return heard.isHeard && std::fabs(heard.distance - distance) < .01f && std::fabs(heard.direction.x - x) < .001f && std::fabs(heard.direction.y - y) < .001f;
    };
    auto silent = [&](const Vector3& sound, float radius = 1000) { const auto heard = r.Hear(listener, sound, radius, d); return !heard.isHeard && !heard.direction.x; };
    const Vector3 same {50, 90, 50}, ahead {150, 50, 50}, corner {150, 150, 50}, alone {1050, 50, 50};
    const float first = std::sqrt(60.f * 60 + 10 * 10), around = first + std::sqrt(40.f * 40 + 90 * 90);

    CHECK(is(corner, std::sqrt(20000.f), std::sqrt(.5f), std::sqrt(.5f))); // without rooms
    CHECK(r.Load(nullptr, 0, UNIT) && r.Openness(UNIT, 7) == -1);
    CHECK(loads(table()) && r.Openness(UNIT, 7) == 1 && r.Openness(UNIT, -1) == -1 && r.Openness(UNIT, 2) == -1 && r.Openness(8, 7) == -1);
#ifndef ICARUS_NATIVE_RESOURCES
    CHECK(r.Load(nullptr, payload(record, 0), UNIT) && r.Openness(UNIT, 7) == 1);
#endif
    CHECK(is(same, 40, 0, 1) && is(listener, 0, 0, 0) && is(ahead, 100, 1, 0) && silent(alone, 2000));
    CHECK(is(corner, around, 60 / first, 10 / first)); // along the door frame
    CHECK(silent(corner, around - 1) && is(corner, around, 60 / first, 10 / first, around + 1) && silent(ahead, 99));
    CHECK(is({150, 50, 150}, std::sqrt(20000.f), std::sqrt(.5f), 0)); // above all rooms it belongs to the nearest
    CHECK(is(corner, std::sqrt(20000.f), std::sqrt(.5f), std::sqrt(.5f), 0)); // heard everywhere

    // Each half of the openness makes the way longer
    r.SetOpenness(UNIT, 7, .5f); CHECK(is(ahead, 200, 1, 0) && is(same, 40, 0, 1));
    r.SetOpenness(UNIT, 7, .25f); CHECK(is(ahead, 300, 1, 0));
    r.SetOpenness(UNIT, 7, -3); CHECK(r.Openness(UNIT, 7) == 0 && silent(ahead) && silent({105, 50, 50}) && is(same, 40, 0, 1));
    r.SetOpenness(UNIT, 7, 1, 2); CHECK(r.Openness(UNIT, 7) == 0);
    r.Update(0), r.Update(.5f); CHECK(near(r.Openness(UNIT, 7), .25f));
    r.Update(.5f); CHECK(near(r.Openness(UNIT, 7), .5f) && is(ahead, 200, 1, 0));
    const auto saved = r.GetChanges(); // as if the fade was over
    CHECK(saved.size() == 1 && saved[0].openness == 1);
    r.SetOpenness(UNIT, 7, 0, 1), r.SetOpenness(UNIT, 7, .5f, 1), r.Update(9); CHECK(r.Openness(UNIT, 7) == .5f); // the last one counts
    r.SetOpenness(UNIT, 1, .5f); CHECK(is(same, 140, 0, 1) && is(ahead, 300, 1, 0));
    r.SetOpenness(UNIT, 99, 0), r.SetOpenness(UNIT, 7, NAN), r.SetOpenness(UNIT, 7, 0, NAN), r.SetOpenness(UNIT, -1, 0);
    CHECK(r.Openness(UNIT, 7) == .5f && r.GetChanges().size() == 2);
    r.Remove(UNIT); CHECK(r.Openness(UNIT, 7) == -1);
    CHECK(loads(table()) && r.Openness(UNIT, 7) == .5f); // it stays when a level comes back
    r.Restore(saved); CHECK(r.Openness(UNIT, 7) == 1 && r.Openness(UNIT, 1) == 1 && r.GetChanges().size() == 1);
    r.Restore({}); CHECK(r.GetChanges().empty());

    CHECK(r.Hear({NAN, 0, 0}, same, 1000, d).isHeard);
    CHECK(d.At(d.volume, 0, 100) == 1 && d.At(d.volume, 100, 100) == 0 && d.At(d.volume, 1e9f, 100) == 0 && near(d.At(d.direct, 50, 100), 126.5f / 255));
    d.nearest = 20; CHECK(d.At(d.volume, 20, 100) == 1 && d.At(d.volume, 5, 100) == 1 && d.At(d.volume, 5, 10) == 0 && near(d.At(d.direct, 60, 100), 126.5f / 255));
    CHECK(d.RadiusOf(-1) == d.radius && d.RadiusOf(0) == 0 && d.RadiusOf(5) == 5);

    auto bad = [&](auto change) { Part p = table(); change(p); CHECK(!loads(p) && r.Openness(UNIT, 7) == -1); };
    for (uint32_t count : {5000u, 200u, UINT32_MAX}) bad([=](Part& p) { p.put(0, count); });
    for (uint32_t site : {4u, ROOMS + 0x38, ROOMS + 0x40, PORTALS + 0x24, PORTALS + 0x30}) {
        bad([=](Part& p) { unlink(p, site); });
        bad([=](Part& p) { move(p, site, END - 4); });
    }
    bad([&](Part& p) { move(p, PORTALS + 0x30, ROOMS + 4); });
    bad([&](Part& p) { move(p, PORTALS + 0x30, PLANES); });
    bad([&](Part& p) { p.put(ROOMS + 0x3C, 0xFFFF); });
    for (uint32_t points : {0u, 2u, 65u, UINT32_MAX}) bad([=](Part& p) { p.put(PORTALS + 0x20, points); });
    for (uint32_t site : {ROOMS + 4, PLANES, PORTALS + 0x10, POLYGONS}) bad([=](Part& p) { p.put(site, 0x7FC00000); });
}

static void groups() {
    constexpr uint32_t GROUPS = 0x40, DEFAULTS = GROUPS + 9 * 0x9C, PRESETS = DEFAULTS + 13 * 4, END = PRESETS + 2 * 0x3C;
    const auto table = [&] {
        Part p{7, ROOT, std::vector<char>(END)};
        put(p, 4, {9, 0});
        p.local(8, GROUPS);
        p.local(0x2C, DEFAULTS);
        p.put(0x38, 2);
        p.local(0x3C, PRESETS);
        for (uint32_t i = 0; i < 9; i++) {
            const uint32_t at = GROUPS + i * 0x9C, parent = i == 0 ? UINT32_MAX : i == 7 ? 1 : i == 8 ? 7 : 0;
            put(p, at + 0x14, {real(i == 0 ? .5f : i == 8 ? .8f : 1), real(i >= 7 ? 2.f : 0), real(22000), real(i == 7 ? .5f : 1), 0});
            p.put(at + 0x70, parent);
        }
        put(p, DEFAULTS, {3, 4, 1, 2, 5, 6, 2, 3, 7, 7, UINT32_MAX, 5, 5});
        p.put(PRESETS, 1);
        put(p, PRESETS + 0x3C, {0, real(-1000), real(-500), 0, real(1.5f), real(.5f), real(-200), real(.01f), real(100), real(.02f), real(90), real(80), real(5000), real(-7), real(250)});
        return p;
    };
    SoundGroups g;
    SectionRecord record;
    auto loads = [&](const Part& p) { record.clear(); CHECK(load(record, {p})); return g.Load(&record, payload(record, 0)); };
    CHECK(!g.IsLoaded() && g.Total(0).volume == 1 && g.Total(5).pitch == 0 && g.Get(3, g.kVolume) == 1 && !g.Preset(0));
    g.Fade(0, g.kVolume, 0, 0), g.Pause(0, true), g.SetOption(AudioBus::Music, 0), g.Update(1), g.Reset(); // nothing there
    CHECK(loads(table()) && g.Count() == 9);
#ifndef ICARUS_NATIVE_RESOURCES
    CHECK(g.Load(nullptr, payload(record, 0)) && g.Count() == 9 && g.Preset(1)->decayTime == 1.5f);
#endif
    CHECK(near(g.Total(8).volume, .4f) && near(g.Total(8).pitch, 4) && near(g.Total(8).reverb, .5f) && !g.Total(8).flags);
    CHECK(g.Resolve(0) == 7 && g.Resolve(UINT32_MAX) == 7 && g.Resolve(0, AudioBus::Music) == 3 && g.Resolve(8, AudioBus::Music) == 8 && g.Resolve(9) == 7);
    CHECK(g.IsWithin(8, 1) && g.IsWithin(8, 0) && g.IsWithin(8, 8) && !g.IsWithin(8, 3) && !g.IsWithin(1, 8) && !g.IsWithin(99, 0) && !g.IsWithin(8, 99));
    CHECK(g.Preset(0)->off && !g.Preset(1)->off && g.Preset(1)->room == -1000 && g.Preset(1)->hfReference == 5000 && g.Preset(1)->density == 80 && g.Preset(1)->lfReference == 250 && !g.Preset(2));

    // A fade goes straight to its end
    g.Fade(7, g.kVolume, 0, 2);
    for (int i = 1; i < 20; i++) { g.Update(.1f); CHECK(near(g.Get(7, g.kVolume), 1 - i * .05f) && near(g.Total(8).volume, .4f * (1 - i * .05f))); }
    g.Update(.2f); CHECK(g.Get(7, g.kVolume) == 0);
    g.Update(5); CHECK(g.Get(7, g.kVolume) == 0);
    g.Change(7, g.kVolume, .5f, 1), g.Update(.5f); CHECK(near(g.Get(7, g.kVolume), .25f));
    g.Fade(7, g.kVolume, 1, 0); CHECK(near(g.Get(7, g.kVolume), .25f)); g.Update(0); CHECK(g.Get(7, g.kVolume) == 1); // the new one counts
    g.Fade(7, g.kFilter, 1, 0), g.Update(0); CHECK(g.Get(7, g.kFilter) == 10);
    g.Fade(7, g.kFilter, 1e6f, 0), g.Update(0); CHECK(g.Get(7, g.kFilter) == 22000);
    g.Fade(7, g.kVolume, NAN, 1), g.Fade(7, g.kVolume, 0, NAN), g.Fade(99, g.kVolume, 0, 0), g.Change(99, g.kVolume, 1, 0), g.Update(1);
    CHECK(g.Get(7, g.kVolume) == 1);
    g.Pause(1, true); CHECK(g.Total(8).flags == 1 && !g.Total(3).flags);
    g.Pause(1, false); CHECK(!g.Total(8).flags);

    // The options stay when a level begins
    g.SetOption(AudioBus::Music, .5f), g.SetOption(AudioBus::Effects, .25f), g.SetOption(AudioBus::Dialog, 7);
    CHECK(near(g.Total(3).volume, .25f) && near(g.Total(8).volume, .1f) && near(g.Total(6).volume, .5f));
    g.SetOption(AudioBus::Dialog, .5f); CHECK(near(g.Total(5).volume, .25f) && near(g.Total(6).volume, .25f) && near(g.Total(2).volume, .125f));
    g.Pause(7, true), g.Fade(7, g.kPitch, 12, 0), g.Update(0), g.Fade(0, g.kVolume, 0, 1);
    g.Reset(), g.Update(1);
    CHECK(near(g.Total(8).volume, .1f) && near(g.Total(8).pitch, 4) && !g.Total(8).flags && near(g.Total(3).volume, .25f));

    // What is malformed changes nothing
    auto bad = [&](auto change) { Part p = table(); change(p); CHECK(!loads(p) && g.Count() == 9); };
    bad([](Part& p) { p.put(4, 0); });
    bad([](Part& p) { p.put(4, 1025); });
    bad([](Part& p) { p.put(4, 200); });
    bad([](Part& p) { p.put(0x38, 2000); });
    bad([](Part& p) { p.put(0x38, 9); });
    for (uint32_t at : {8u, 0x2Cu, 0x3Cu}) bad([at](Part& p) { unlink(p, at); });
    bad([&](Part& p) { move(p, 0x2C, END - 8); });
    bad([&](Part& p) { p.put(GROUPS + 0x70, 1); }); // 0 is in 1, and 1 in 0
    bad([&](Part& p) { p.put(GROUPS + 3 * 0x9C + 0x70, 9); });
    bad([&](Part& p) { p.put(GROUPS + 3 * 0x9C + 0x14, 0x7FC00000); });
    for (uint32_t i : {0u, 4u, 5u, 6u, 7u, 8u}) bad([&](Part& p) { p.put(DEFAULTS + i * 4, 9); });
    record.clear();
    CHECK(!g.Load(&record, 0) && !g.Load(nullptr, 0));
    const uint32_t broken[15] {0, 0x7FC00000};
    CHECK(ReadReverb(broken).off);
    CHECK(near(PitchRatio(12), 2) && near(PitchRatio(-12), .5f) && near(PitchRatio(1e9f), 32));
    g.Clear();
    CHECK(!g.IsLoaded());
}

int main() {
    SOUND_Init();
    groups();
    rooms();
    selector();
    stitching();
    cues();
    checkValid();

    auto good = [](auto change) { check(0, true, change); };
    auto bad = [](auto change) { check(0, false, change); };
    good([](Part& p) { unlink(p, nodeAt(kWave) + 4); });                        // the engine skips it
    good([](Part& p) { p.put(nodeAt(kStitching), 99); move(p, nodeAt(kStitching) + 4, UNKNOWN); }); // unknown types are kept
    good([](Part& p) { p.put(STITCHING + 4, 0); unlink(p, STITCHING); });       // no parts
    good([](Part& p) { p.put(PARTS + 12, 0); unlink(p, PARTS + 8); });          // no points
    bad([](Part& p) { move(p, nodeAt(kStitching) + 4, BYTES - 8); });
    bad([](Part& p) { unlink(p, STITCHING); });
    bad([](Part& p) { unlink(p, STITCHING); p.put(STITCHING, PARTS); });
    bad([](Part& p) { p.put(STITCHING + 4, 0x10000000); });                     // parts past the end
    bad([](Part& p) { unlink(p, PARTS + 8); });
    bad([](Part& p) { p.put(PARTS + 12, 10); });                                // points past the end
    bad([](Part& p) { move(p, PARTS + 8, BYTES - 8); });
    bad([](Part& p) { move(p, nodeAt(kAssignment) + 4, BYTES - 0x10); });       // all of its fields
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
    bad([](Part& p) { move(p, MIX, nodeAt(kAssignment)); });
    bad([](Part& p) { move(p, ENVELOPE, nodeAt(kEnvelope)); });
    bad([](Part& p) { unlink(p, MIX); p.put(MIX, nodeAt(kSilence)); });
    for (auto i : {kSilence, kAssignment, kReference, kStream, kEnvelope, kStitching})      // required data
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
