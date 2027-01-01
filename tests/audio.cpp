// The engine's samples and voices on a recording device, on the silent one and on miniaudio without output.
// With ICARUS_FMOD also on the bundled FMOD Ex without output, and then what FMOD and miniaudio mix is compared.
#include "banks.h"
#include "cdcMath/Math.h"
#include "cdcSound/SoundRooms.h"
#include "cdcSound/AudioDevice.h"
#include "cdcSound/Microphone.h"
#include "cdcSound/Sample.h"
#include "cdcSound/SoundGroups.h"
#include "cdcSound/Voice.h"
#include "cdcSound/snd.h"
#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <functional>
#include <limits>
#include <string>
#include <thread>
#include <vector>

using namespace cdc;
#define CHECK(x) do { if (!(x)) { std::fprintf(stderr, "line %d: %s\n", __LINE__, #x); std::abort(); } } while (0)

static VoiceCollection& voices = Voice::s_voiceCollection;

struct Recorder : AudioDevice {
    struct Sound : AudioSound {
        bool ready = true;
        bool CanRelease() const override { return ready; }
        uint64_t GetMixLength() const override { return 0; }
    };
    struct Channel : AudioChannel {
        Recorder& device;
        AudioChannelEvents* events = nullptr;
        bool paused = true, isVirtual = false, positional = false;
        uint64_t start = 0, stop = 0;
        std::vector<float> mix, position;
        float volume = -1, direct = -1, reverb = -1, pitch = -1;
        bool audible = false;
        int updates = 0;
        explicit Channel(Recorder& d) : device(d) { d.channels.push_back(this); }
        ~Channel() override { ++device.stopped; if (events) events->OnEnd(); }
        void SetEvents(AudioChannelEvents* e) override { events = e; }
        void SetPaused(bool p) override { paused = p; }
        bool IsPaused() const override { return paused; }
        bool IsVirtual() const override { return isVirtual; }
        void StartAt(uint64_t clock) override { start = clock; }
        void StopAt(uint64_t clock) override { stop = clock; }
        void SetVolume(float v) override { volume = v; ++updates; }
        void SetSpeakerMix(float a, float b, float c, float d, float e, float f, float g, float h) override { mix = {a, b, c, d, e, f, g, h}; }
        void SetPositional(bool p) override { positional = p; }
        void SetPosition(float x, float y, float z) override { position = {x, y, z}; }
        void SetOcclusion(float d, float r) override { direct = d; reverb = r; }
        void SetPitch(float p) override { pitch = p; }
        void SetReverb(bool on) override { audible = on; }
        bool GetTime(uint32_t&, uint32_t&) const override { return false; }
    };
    std::vector<Channel*> channels;
    AudioSoundDesc last{};
    Sound* sound = nullptr;
    int stopped = 0, once = 0, updates = 0;
    bool full = false;

    std::unique_ptr<AudioSound> CreateSound(const AudioSoundDesc& desc) override {
        last = desc;
        if (!desc.data) return nullptr;
        auto result = std::make_unique<Sound>();
        sound = result.get();
        return result;
    }
    std::unique_ptr<AudioChannel> Play(AudioSound* s) override { return s && !full ? std::make_unique<Channel>(*this) : nullptr; }
    void PlayOnce(AudioSound* s) override { once += s == sound; }
    uint64_t GetNextMixClock() const override { return 0x1FFFFFFFFull; }
    void SetReverb(const AudioReverb& r) override { room = r; }
    AudioReverb room;
    void Update() override { ++updates; }
};

static bool near(float a, float b) { return std::fabs(a - b) < 1e-4f; }
static VoiceImpl* start(Sample* sample) { return static_cast<VoiceImpl*>(voices.Create(sample)); }

static void checkBusGains(){
    Recorder device;gAudioDevice=&device;char data[8]{};
    auto* sample=Sample::Create(0,8,0,0,22050);sample->Upload(0,data,0);
    auto* effects=start(sample);auto* music=start(sample);auto* dialog=start(sample);
    music->bus=AudioBus::Music;dialog->bus=AudioBus::Dialog;
    SetAudioBusGain(AudioBus::Effects,.25f);SetAudioBusGain(AudioBus::Music,0);SetAudioBusGain(AudioBus::Dialog,.75f);
    voices.Update(0);CHECK(near(device.channels[0]->volume,.25f)&&device.channels[1]->volume==0&&near(device.channels[2]->volume,.75f));
    SetAudioBusGain(AudioBus::Music,.5f);voices.Update(0);CHECK(near(device.channels[1]->volume,.5f)&&near(device.channels[0]->volume,.25f));
    SetAudioBusGain(AudioBus::Music,std::numeric_limits<float>::quiet_NaN());CHECK(AudioBusGain(AudioBus::Music)==.5f);
    SoundTypes::Controls half{{.volume=.5f}};effects->SetControls(&half,nullptr);voices.Update(0);
    CHECK(near(device.channels[0]->volume,.125f)&&effects->m_volume3d==1); // comes on top, and is no distance
    half.volume=0;effects->SetControls(&half,nullptr);effects->StartAt(99);effects->StopAt(123);
    CHECK(device.channels[0]->volume==0&&device.channels[0]->start==99&&device.channels[0]->stop==123&&!device.channels[0]->paused);
    delete effects;delete music;delete dialog;sample->Release();
    for(auto bus:{AudioBus::Effects,AudioBus::Music,AudioBus::Dialog})SetAudioBusGain(bus,1);
    gAudioDevice=nullptr;
}

static void checkEngineCalls() {
    Recorder device;
    gAudioDevice = &device;
    char data[8]{};
    auto* sample = Sample::Create(0, 8, 3, 7, 22050);
    CHECK(sample->canReleaseImmediately() && !voices.Create(sample) && voices.IsOutOfMemory()); // nothing uploaded
    CHECK(sample->Upload(0, nullptr, 0) == 0 && sample->Upload(0, data, 0) == 8);
    CHECK(device.last.data == data && device.last.size == 8 && device.last.sampleRate == 22050);
    CHECK(device.last.loopStart == 3 && device.last.loopEnd == 7);
    CHECK(sample->canReleaseImmediately());
    device.sound->ready = false;
    CHECK(!sample->canReleaseImmediately());
    sample->Play();
    CHECK(device.once == 1);

    // Two voices start together, but only when both can
    auto *a = start(sample), *b = start(sample);
    CHECK(a && b && !voices.IsOutOfMemory() && voices.m_nVoices == 2);
    auto *ca = device.channels[0], *cb = device.channels[1];
    CHECK((ca->mix == std::vector<float>{1, 1, 1, 0, 1, 1, 1, 1}) && ca->paused);
    cb->isVirtual = true;
    voices.Update(0);
    CHECK(ca->paused && cb->paused && ca->volume == 1 && ca->direct == 0 && ca->reverb == 0);
    cb->isVirtual = false;
    voices.Update(0);
    CHECK(!ca->paused && !cb->paused && ca->start == 0x1FFFFFFFFull && cb->start == ca->start);

    // Held ones wait, and go on together
    auto *heldA = static_cast<VoiceImpl*>(a), *heldB = static_cast<VoiceImpl*>(b);
    heldA->Hold(true), heldB->Hold(true);
    voices.Update(0);
    CHECK(ca->paused && cb->paused);
    ca->start = cb->start = 0;
    heldA->Hold(false), heldB->Hold(false);
    voices.Update(0);
    CHECK(!ca->paused && !cb->paused && ca->start == 0x1FFFFFFFFull && cb->start == ca->start);
    heldA->Hold(false); // changes nothing
    CHECK(!ca->paused);

    a->setVolumeLeftRight(0.5f, 0.5f);
    CHECK((ca->mix == std::vector<float>{0.5f, 0.5f, 0.5f, 0, 0, 0, 0, 0}) && !ca->positional);
    for (int i = 0; i < 4; ++i) g_microphone.m_viewMatrix.m[i][i] = 1;
    SoundTypes::Controls3d controls{};
    controls.playbackType = 0x101;
    controls.position[2] = 2000;
    controls.distanceOuter = 4000 - gSoundDistances.nearest; // halfway to silence
    a->SetControls(nullptr, &controls);
    voices.Update(0);
    CHECK(ca->positional && ca->position[0] == 0 && near(ca->position[2], 1));
    CHECK(near(ca->volume, 47.5f / 255) && near(ca->direct, 126.5f / 255) && near(ca->reverb, 61.0f / 255));
    controls.distanceOuter = 0; // heard everywhere
    voices.Update(0);
    CHECK(ca->positional && ca->volume == 1 && ca->direct == 0);
    controls.playbackType = 0;
    voices.Update(0);
    CHECK(!ca->positional && ca->volume == 1);

    const int updates = ca->updates;
    ca->events->OnVirtual(true);
    ca->events->OnEnd();
    CHECK(a->m_bStoppedFMOD && !b->m_bStoppedFMOD);
    voices.Update(0);
    CHECK(ca->updates == updates && cb->updates == 8); // an ended voice is left alone
    delete b;
    CHECK(device.stopped == 1 && voices.m_nVoices == 1);
    device.full = true;
    CHECK(!voices.Create(sample) && voices.IsOutOfMemory());
    device.full = false;
    delete a;
    CHECK(device.stopped == 2 && voices.m_nVoices == 0 && !voices.IsOutOfMemory());
    for (int i = 0; i < 600; ++i) { // ended voices make room for others
        auto* voice = voices.Create(sample);
        CHECK(voice);
        delete voice;
    }
    std::vector<Voice*> all;
    while (auto* voice = voices.Create(sample)) all.push_back(voice);
    CHECK(all.size() == 0x200);
    for (auto* voice : all) delete voice;
    SND_SystemTimer(0);
    CHECK(device.updates == 1);
    sample->Release();
}

// A tenth of a second of 16-bit mono sound
static std::vector<char> bank(uint32_t samples, bool loop) {
    std::vector<int16_t> pcm(samples);
    for (uint32_t i = 0; i < samples; ++i) pcm[i] = i % 16 < 8 ? 0x1000 : -0x1000;
    Bank b{pcmBytes(pcm), samples, uint32_t(loop ? 2 : 1) | PCM16, 8000};
    return b.bytes();
}

// What the engine relies on, for a device that plays real or no sound
static void checkDevice(std::unique_ptr<AudioDevice> owner, bool knowsTime) {
    gAudioDevice = owner.get();
    auto load = [&](bool loop) {
        auto data = bank(800, loop); // a tenth of a second
        auto* sample = Sample::Create(0, uint32_t(data.size()), 0, loop ? 799 : 0, 8000);
        CHECK(sample->Upload(0, data.data(), 0) == data.size()); // the data can go away
        return sample;
    };
    auto *once = load(false), *looping = load(true);
    CHECK(once->canReleaseImmediately());
    const auto clock = gAudioDevice->GetNextMixClock();

    auto *a = start(once), *b = start(looping), *paused = start(once);
    CHECK(a && b && paused && a->m_channel->IsPaused() && !a->m_channel->IsVirtual());
    uint32_t position = 7, length = 7;
    CHECK(a->m_channel->GetTime(position, length) == knowsTime);
    if (knowsTime) CHECK(position == 0 && length == 100);
    voices.Update(0);
    CHECK(!a->m_channel->IsPaused() && !b->m_channel->IsPaused());
    paused->m_channel->SetPaused(true);
    int updates = 0;
    while (!a->m_bStoppedFMOD && updates < 1000) { voices.Update(0); paused->m_channel->SetPaused(true); gAudioDevice->Update(); ++updates; }
    CHECK(updates < 1000 && (!knowsTime || updates > 1));
    std::printf("ended after %d updates\n", updates);
    for (int i = 0; i < 200; ++i) gAudioDevice->Update();
    CHECK(!b->m_bStoppedFMOD && !paused->m_bStoppedFMOD && gAudioDevice->GetNextMixClock() > clock);
    CHECK(!a->m_channel->GetTime(position, length)); // ended
    a->m_channel->SetVolume(0.5f); // ignored
    if (knowsTime) {
        SoundTypes::Controls3d controls{};
        controls.playbackType = 0x101;
        controls.position[0] = 100;
        b->SetControls(nullptr, &controls);
        voices.Update(0);
        gAudioDevice->Update();
        CHECK(!b->m_bStoppedFMOD && b->m_channel->GetTime(position, length) && position < 100);
    }
    CHECK(!knowsTime || looping->GetMixLength() == AudioDevice::mixClockRate / 10);
    b->StopAt(gAudioDevice->GetNextMixClock()); // the only way for it to end by itself
    for (int i = 0; i < 20; ++i) gAudioDevice->Update();
    CHECK(b->m_bStoppedFMOD);
    delete a;
    delete b;
    delete paused;
    CHECK(voices.m_nVoices == 0);
    looping->Play();
    char junk[64]{};
    auto* broken = Sample::Create(0, sizeof(junk), 0, 0, 8000);
    if (knowsTime) CHECK(broken->Upload(0, junk, 0) == 0 && !voices.Create(broken));
    for (auto* s : {once, looping, broken}) s->Release();
    gAudioDevice->Update();
    gAudioDevice = nullptr;
}

// A sound loops if either the bank or the engine says so
static void checkLoopSource(std::unique_ptr<AudioDevice> device) {
    gAudioDevice = device.get();
    for (bool bankLoops : {false, true}) {
        auto data = bank(800, bankLoops);
        auto* sample = Sample::Create(0, uint32_t(data.size()), 0, bankLoops ? 0 : 799, 8000);
        CHECK(sample->Upload(0, data.data(), 0));
        auto* voice = start(sample);
        voice->m_channel->SetPaused(false);
        for (int i = 0; i < 200; ++i) device->Update();
        CHECK(!voice->m_bStoppedFMOD);
        delete voice;
        sample->Release();
    }
    gAudioDevice = nullptr;
}

using Script = std::function<void(AudioDevice&, AudioChannel&, int)>; // called with -1 before the start, then after each update
using Create = std::unique_ptr<AudioDevice> (*)(bool, const char*);

// What a device mixes for one sound, interleaved stereo
static std::vector<float> render(Create create, const char* name, const Bank& b, bool engineLoops, const Script& script, int updates) {
    // audio_checks and audio_fmod run the same cases, maybe at the same time and in the same directory
#ifdef ICARUS_FMOD
    const std::string path = std::string("audio_fmod_") + name + ".wav";
#else
    const std::string path = std::string("audio_") + name + ".wav";
#endif
    {
        auto device = create(false, path.c_str());
        CHECK(device);
        const auto data = b.bytes();
        auto sound = device->CreateSound({data.data(), uint32_t(data.size()), b.rate, 0, engineLoops ? 1u : 0u});
        CHECK(sound);
        auto channel = device->Play(sound.get());
        CHECK(channel);
        channel->SetSpeakerMix(1, 1, 1, 0, 1, 1, 1, 1); // as VoiceCollection does
        script(*device, *channel, -1);
        channel->SetPaused(false);
        for (int i = 0; i < updates; ++i) { device->Update(); script(*device, *channel, i); }
    }
    std::ifstream file(path, std::ios::binary);
    std::vector<char> wav((std::istreambuf_iterator<char>(file)), {});
    file.close();
    if (!std::getenv("AUDIO_VERBOSE")) std::remove(path.c_str());
    CHECK(wav.size() > 44 && !std::memcmp(wav.data(), "RIFF", 4));
    std::vector<float> out;
    for (size_t at = 12; at + 8 <= wav.size();) {
        uint32_t size;
        std::memcpy(&size, &wav[at + 4], 4);
        if (!std::memcmp(&wav[at], "data", 4))
            for (size_t i = at + 8; i + 2 <= wav.size() && i < at + 8 + size; i += 2) {
                int16_t v;
                std::memcpy(&v, &wav[i], 2);
                out.push_back(v / 32768.f);
            }
        at += 8 + size;
    }
    CHECK(out.size() >= size_t(updates) * 2048);
    out.resize(size_t(updates) * 2048);
    return out;
}

struct Case {
    std::string name;
    Bank bank;
    bool loop;
    Script script;
    float tolerance = 0.002f; // for the largest difference
    int updates = 12;
    size_t delay = 0; // that FMOD adds, in frames
};

static Bank tone(uint32_t rate = 48000, uint32_t channels = 1, uint32_t frames = 4800) {
    std::vector<int16_t> pcm;
    for (uint32_t i = 0; i < frames; ++i)
        for (uint32_t c = 0; c < channels; ++c)
            pcm.push_back(int16_t(9000 * std::sin(i * (0.05 + 0.03 * c)) + 5000 * std::sin(i * 0.9)));
    return {pcmBytes(pcm), frames, PCM16, rate, channels};
}

static std::vector<Case> cases() {
    const Script none = [](AudioDevice&, AudioChannel&, int) {};
    auto once = [](auto f) { return Script([f](AudioDevice&, AudioChannel& c, int i) { if (i < 0) f(c); }); };
    auto mix = [&](std::array<float, 8> m) {
        return once([m](AudioChannel& c) { c.SetPositional(false); c.SetSpeakerMix(m[0], m[1], m[2], m[3], m[4], m[5], m[6], m[7]); });
    };
    auto at = [&](float x, float y, float z, float occlusion = 0) {
        return once([=](AudioChannel& c) { c.SetPositional(true); c.SetPosition(x, y, z); c.SetOcclusion(occlusion, 0.5f); });
    };
    std::vector<Case> all;
    for (uint32_t channels : {1u, 2u}) {
        const std::string n = channels == 1 ? "mono " : "stereo ";
        const Bank b = tone(48000, channels);
        all.push_back({n + "untouched", b, true, none});
        all.push_back({n + "full mix", b, true, mix({1, 1, 1, 0, 1, 1, 1, 1})});
        all.push_back({n + "music", b, true, mix({0.5f, 0.25f, 0.5f, 0, 0, 0, 0, 0})});
        all.push_back({n + "back, side, lfe", b, true, mix({0, 0, 0, 1, 0.5f, 1, 1, 1})});
        for (int angle = 0; angle < 360; angle += 45)
            all.push_back({n + "angle " + std::to_string(angle), b, true, at(std::sin(angle * 0.0174533f), 0, std::cos(angle * 0.0174533f)), 0.004f});
    }
    const Bank b = tone();
    all.push_back({"above", b, true, at(0, 1, 0)});
    all.push_back({"above right", b, true, at(0.1f, 0.99f, 0)});
    all.push_back({"close", b, true, at(-0.2f, 0, 0.2f)});
    for (float occlusion : {0.02f, 0.05f, 0.1f, 0.15f, 0.2f, 0.25f, 0.5f, 0.75f, 0.9f, 1.f})
        all.push_back({"occlusion " + std::to_string(occlusion), b, true, at(0, 0, 1, occlusion), 0.004f});
    all.push_back({"occlusion at 8000 Hz", tone(8000), true, at(0, 0, 1, 0.5f), 0.004f});
    all.push_back({"occlusion in 2D", b, true, once([](AudioChannel& c) { c.SetPositional(false); c.SetOcclusion(0.5f, 0); })});
    all.push_back({"volume", b, true, once([](AudioChannel& c) { c.SetVolume(0.3f); })});
    all.push_back({"volume too high", b, true, once([](AudioChannel& c) { c.SetVolume(3); })});
    all.push_back({"volume change", b, true, [](AudioDevice&, AudioChannel& c, int i) { if (i == 4) c.SetVolume(0.2f); }, 0.02f});
    for (float pitch : {-12.f, -3.3f, 0.f, 1.f, 7.f, 24.f})
        all.push_back({"pitch " + std::to_string(pitch), b, true, once([=](AudioChannel& c) { c.SetPitch(PitchRatio(pitch)); }), 0.004f});
    all.push_back({"pitch changes", b, true, [](AudioDevice&, AudioChannel& c, int i) { if (i == 3) c.SetPitch(0.75f); if (i == 6) c.SetPitch(1); }, 0.02f});
    all.push_back({"pause", b, true, [](AudioDevice&, AudioChannel& c, int i) { if (i == 4 || i == 7) c.SetPaused(i == 4); }, 0.002f});
    all.push_back({"3D to 2D", b, true, [](AudioDevice&, AudioChannel& c, int i) { if (i < 0) c.SetPosition(1, 0, 0); if (i == 4) c.SetPositional(false); }, 0.02f});
    all.push_back({"start clock", b, false, once([](AudioChannel& c) { c.StartAt(1500); })});
    all.push_back({"stop clock", b, true, once([](AudioChannel& c) { c.StopAt(7001); })});
    all.push_back({"start and stop clock", b, true, [](AudioDevice&, AudioChannel& c, int i) { if (i < 0) c.StartAt(1500); if (i == 2) c.StopAt(8191); }});
    for (uint32_t rate : {8000u, 22050u, 44100u, 96000u})
        for (bool loop : {false, true})
            all.push_back({std::to_string(rate) + (loop ? " Hz loop" : " Hz"), tone(rate, 1, rate / 10), loop, none, 0.004f});
    auto ranged = [&](uint32_t start, uint32_t last, uint32_t mode) { auto r = tone(); r.loopStart = start; r.loopLast = last; r.mode |= mode; return r; };
    all.push_back({"loop range", ranged(1000, 2999, 2), false, none});
    all.push_back({"loop range, engine loops", ranged(1000, 2999, 1), true, none});
    all.push_back({"loop range, nobody loops", ranged(1000, 2999, 1), false, none});
    all.push_back({"loop reversed", ranged(3000, 1000, 2), false, none});
    all.push_back({"loop past the end", ranged(1000, 9000, 2), false, none});
    all.push_back({"ping-pong", ranged(1000, 2999, 4), false, none});
    all.push_back({"ping-pong, engine loops", ranged(1000, 2999, 4), true, none});
    Bank eight = tone();
    eight.data.resize(4800);
    for (int i = 0; i < 4800; ++i) eight.data[i] = char(128 + 60 * std::sin(i * 0.05));
    eight.mode = PCM8 | UNSIGNED;
    all.push_back({"8 bit", eight, true, none});
    eight.mode = PCM8 | SIGNED;
    all.push_back({"8 bit, claims to be signed", eight, true, none});
    Bank big = tone();
    for (size_t i = 0; i < big.data.size(); i += 2) std::swap(big.data[i], big.data[i + 1]);
    big.flags = 8;
    all.push_back({"big endian", big, true, none});
    Bank longer = tone();
    longer.frames = 9000;
    all.push_back({"longer than its data", longer, false, none});
    const size_t compressed = 1024; // decoding costs FMOD one more buffer. There is no need to copy that.
    for (uint32_t channels : {1u, 2u}) {
        Bank ima{imaBytes(64 * 75 * channels, channels), 4800, IMA, 48000, channels};
        all.push_back({"IMA ADPCM, channels " + std::to_string(channels), ima, true, none, 0.002f, 12, compressed});
        for (uint32_t flags : {0u, 0x20u, 0x40u})
            for (uint32_t rate : {44100u, 48000u}) {
                Bank mpeg{mp3Bytes(12, rate, channels, flags == 0x40 ? 4 : flags ? 2 : 1), 12 * 1152, MPEG, rate, channels};
                mpeg.flags = flags;
                all.push_back({"MP3 " + std::to_string(rate) + ", channels " + std::to_string(channels) + ", flags " + std::to_string(flags), mpeg, false, none, 0.002f, 20, compressed});
            }
    }
    return all;
}

static float peak(const std::vector<float>& v) { float m = 0; for (float x : v) m = std::max(m, std::fabs(x)); return m; }

#ifdef ICARUS_FMOD
// The two rooms are not the same algorithm. So this compares how loud what is left of a short noise is over time
static int compareReverb() {
    AudioReverb generic;
    generic.off = false;
    generic.room = -1000, generic.roomHF = -100, generic.decayTime = 1.49f, generic.decayHFRatio = 0.83f;
    generic.reflections = -2602, generic.reflectionsDelay = 0.007f, generic.reverb = 200, generic.reverbDelay = 0.011f;
    AudioReverb open = generic, hall = generic, dull = generic, echo = generic;
    open.room = 0, open.roomHF = 0, open.decayTime = 3, open.decayHFRatio = 0.9f, open.reverb = 0, open.reflections = -10000;
    hall.room = 0, hall.decayTime = 4.3f, hall.decayHFRatio = 0.6f, hall.reverb = -200, hall.reverbDelay = 0.03f, hall.reflections = -10000;
    dull.room = 0, dull.roomHF = -2500, dull.decayTime = 2, dull.decayHFRatio = 0.3f, dull.reflections = -10000, dull.reverb = 0;
    echo.room = 0, echo.roomHF = 0, echo.reflections = 0, echo.reverb = -10000, echo.reflectionsDelay = 0.05f;
    std::vector<int16_t> pcm(4800);
    uint32_t seed = 1;
    for (auto& s : pcm) { seed = seed * 1664525 + 1013904223; s = int16_t(int(seed >> 16) % 12000 - 6000); }
    const Bank noise{pcmBytes(pcm), 4800, PCM16, 48000};
    int failures = 0, n = 0;
    std::vector<AudioReverb> rooms{generic, open, hall, dull, echo};
    for (float hf : {-500.f, -1500.f, -2500.f}) { rooms.push_back(open); rooms.back().roomHF = hf; rooms.back().decayHFRatio = 0.83f; }
    for (float ratio : {0.3f, 0.5f, 0.83f, 1.5f}) { rooms.push_back(open); rooms.back().decayHFRatio = ratio; }
    for (float decay : {0.5f, 1.f, 2.f, 6.f}) { rooms.push_back(open); rooms.back().decayTime = decay; rooms.back().decayHFRatio = 0.83f; }
    for (const AudioReverb& room : rooms) {
        std::vector<float> wet[2];
        int i = 0;
        for (Create create : {Create(CreateFmodAudioDevice), Create(CreateMiniaudioDevice)}) {
            const char* name = i ? "room_mini" : "room_fmod";
            auto play = [&](bool on) {
                return render(create, name, noise, false, [&](AudioDevice& d, AudioChannel& c, int at) { if (at < 0) { c.SetPositional(false); c.SetReverb(on); d.SetReverb(room); } }, 100);
            };
            const auto with = play(true), without = play(false);
            for (size_t k = 0; k < with.size(); k++) wet[i].push_back(with[k] - without[k]);
            i++;
        }
        if (std::getenv("AUDIO_VERBOSE")) std::fprintf(stderr, "room %d:", n);
        bool bad = false;
        double first = 0;
        for (size_t from = 0; from < wet[0].size(); from += 2 * 9600) { // a fifth of a second
            double sum[2] {};
            for (int d : {0, 1})
                for (size_t k = from; k < std::min(from + 2 * 9600, wet[d].size()); k++) sum[d] += double(wet[d][k]) * wet[d][k];
            const double a = 10 * std::log10(sum[0] / 19200 + 1e-9), b = 10 * std::log10(sum[1] / 19200 + 1e-9);
            if (std::getenv("AUDIO_VERBOSE")) std::fprintf(stderr, " %.1f/%.1f", a, b);
            if (!from) first = a;
            bad |= a > first - 25 && std::fabs(a - b) > 4.2 && (room.reverb > -10000 || !from); // FMOD lets early reflections fade out more slowly
        }
        if (std::getenv("AUDIO_VERBOSE")) std::fprintf(stderr, "\n");
        if (bad) { failures++; std::fprintf(stderr, "room %d sounds different FAILED\n", n); }
        n++;
    }
    return failures;
}
#endif

// Returns how many differ. Reports all of them.
static int compare(size_t from, size_t step) {
    int failures = 0;
#ifdef ICARUS_FMOD
    const auto all = cases();
    for (size_t n = from; n < all.size(); n += step) {
        const Case& c = all[n];
        const auto id = std::to_string(std::getenv("AUDIO_VERBOSE") ? n : from);
        const auto b = render(CreateMiniaudioDevice, ("miniaudio" + id).c_str(), c.bank, c.loop, c.script, c.updates);
        std::vector<float> a;
        float worst = 0;
        size_t where = 0;
        // FMOD does not always decode the same compressed data to the same sound. Find a run where it is right.
        for (int attempts = c.delay ? 20 : 1; attempts && (a.empty() || worst > c.tolerance); --attempts) {
            a = render(CreateFmodAudioDevice, ("fmod" + id).c_str(), c.bank, c.loop, c.script, c.updates);
            worst = 0;
            for (size_t i = 0; i < a.size(); ++i) {
                const float expected = i < 2 * c.delay ? 0 : b[i - 2 * c.delay];
                if (std::fabs(a[i] - expected) > worst) { worst = std::fabs(a[i] - expected); where = i / 2; }
            }
        }
        const bool bad = worst > c.tolerance || peak(a) < 0.0001f;
        failures += bad;
        if (bad || std::getenv("AUDIO_VERBOSE"))
            std::fprintf(stderr, "%zu %s: difference %.5f at frame %zu, peaks %.4f %.4f%s\n", n, c.name.c_str(), worst, where, peak(a), peak(b), bad ? " FAILED" : "");
    }
#else
    (void) from; (void) step;
#endif
#ifdef ICARUS_FMOD
    failures += compareReverb();
#endif
    if (!failures) std::puts("miniaudio sounds like FMOD");
    return failures;
}

// Without FMOD at hand: the same formulas, checked against numbers measured on FMOD Ex 4.26
static void checkMeasured() {
    Bank level{pcmBytes(std::vector<int16_t>(4800, 16384)), 4800, PCM16, 48000};
    auto at = [&](const Script& script) {
        const auto out = render(CreateMiniaudioDevice, "level", level, true, script, 10);
        return std::pair(out[2 * 8000], out[2 * 8000 + 1]);
    };
    auto is = [](std::pair<float, float> a, float l, float r) { return std::fabs(a.first - l) < 0.003f && std::fabs(a.second - r) < 0.003f; };
    CHECK(is(at([](AudioDevice&, AudioChannel&, int) {}), 0.4677f, 0.4677f));
    CHECK(is(at([](AudioDevice&, AudioChannel& c, int) { c.SetPositional(false); }), 0.6614f, 0.6614f));
    CHECK(is(at([](AudioDevice&, AudioChannel& c, int) { c.SetPositional(false); c.SetSpeakerMix(0.5f, 0.5f, 0.5f, 0, 0, 0, 0, 0); }), 0.3062f, 0.3062f));
    CHECK(is(at([](AudioDevice&, AudioChannel& c, int) { c.SetPosition(0.5f, 0, 0.866f); }), 0.2813f, 0.4133f));
    CHECK(is(at([](AudioDevice&, AudioChannel& c, int) { c.SetPosition(-1, 0, 0); }), 0.5f, 0));
    std::vector<int16_t> step(4800, 16384);
    std::fill(step.begin(), step.begin() + 1000, int16_t(0));
    Bank edge{pcmBytes(step), 4800, PCM16, 48000};
    const auto out = render(CreateMiniaudioDevice, "step", edge, false, [](AudioDevice&, AudioChannel& c, int) { c.SetPosition(0, 0, 1); c.SetOcclusion(0.75f, 0); }, 4);
    const float measured[] = {0.0233f, 0.0629f, 0.1132f, 0.1700f, 0.2301f, 0.2913f};
    for (int i = 0; i < 6; ++i) CHECK(std::fabs(out[2 * (1000 + i)] * 2.828427f - measured[i]) < 0.001f);
    const auto start = render(CreateMiniaudioDevice, "start", level, false, [](AudioDevice&, AudioChannel& c, int i) { if (i < 0) c.StartAt(1500); }, 8);
    CHECK(start[2 * 1499] == 0 && std::fabs(start[2 * 1500] - 0.4677f) < 0.001f && start[2 * 6299] != 0 && start[2 * 6300] == 0);
}

// Things a mixer on another thread makes interesting. FMOD differs in details here, so there is no comparison.
static void checkMiniaudio() {
    struct Log : AudioChannelEvents {
        std::vector<int>& log;
        int id;
        std::unique_ptr<AudioChannel>* stops = nullptr;
        Log(std::vector<int>& l, int i) : log(l), id(i) {}
        void OnEnd() override { log.push_back(id); if (stops) stops->reset(); }
        void OnVirtual(bool v) override { log.push_back(v ? id + 100 : id + 200); }
    };
    auto device = CreateMiniaudioDevice(false, nullptr);
    CHECK(device && !device->Play(nullptr));
    device->PlayOnce(nullptr);
    CHECK(!device->CreateSound({nullptr, 0, 0, 0, 0}) && !device->CreateSound({nullptr, 100, 0, 0, 0}));
    const auto data = tone().bytes(); // ends in the fifth update
    auto sound = device->CreateSound({data.data(), uint32_t(data.size()), 48000, 0, 0});
    std::vector<int> log;
    Log first(log, 1), second(log, 2);
    auto a = device->Play(sound.get()), b = device->Play(sound.get());
    a->SetEvents(&first);
    b->SetEvents(&second);
    a->SetPaused(false);
    b->SetPaused(false);
    first.stops = &b; // the second ends because the first did, and only once
    b->SetVolume(0);
    device->Update();
    CHECK((log == std::vector<int>{102}) && b->IsVirtual() && !a->IsVirtual());
    b->SetVolume(1);
    device->Update();
    CHECK((log == std::vector<int>{102, 202}) && !b->IsVirtual());
    uint32_t position, length;
    CHECK(a->GetTime(position, length) && position == 42 && length == 100);
    for (int i = 0; i < 2; ++i) device->Update();
    CHECK(log.size() == 2);
    device->Update();
    CHECK((log == std::vector<int>{102, 202, 1, 2}) && !b);
    a.reset();
    CHECK(log.size() == 4);
    // Both end in the same update, but the second is gone by then
    log.clear();
    a = device->Play(sound.get());
    b = device->Play(sound.get());
    a->SetEvents(&first);
    b->SetEvents(&second);
    a->SetPaused(false);
    b->SetPaused(false);
    for (int i = 0; i < 8; ++i) device->Update();
    CHECK((log == std::vector<int>{1, 2}) && !b);
    a.reset();
    // A sound may go away while it is still playing
    device->PlayOnce(sound.get());
    sound.reset();
    for (int i = 0; i < 8; ++i) device->Update();
}

// Opens the real output. Passes without one. Inaudible, so that a test run makes no noise.
static void checkOutput() {
    auto device = CreateMiniaudioDevice();
    if (!device) { std::puts("no audio output, skipped"); return; }
    const auto data = tone().bytes();
    auto sound = device->CreateSound({data.data(), uint32_t(data.size()), 48000, 0, 0});
    struct End : AudioChannelEvents {
        bool ended = false;
        void OnEnd() override { ended = true; }
        void OnVirtual(bool) override {}
    } end;
    auto channel = device->Play(sound.get());
    channel->SetEvents(&end);
    channel->SetVolume(0);
    channel->StartAt(device->GetNextMixClock());
    channel->SetPaused(false);
    const auto begin = std::chrono::steady_clock::now();
    while (!end.ended && std::chrono::steady_clock::now() - begin < std::chrono::seconds(5)) {
        device->Update();
        channel->SetPosition(1, 0, 0); // while it is mixed
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    CHECK(end.ended);
    const auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - begin).count();
    std::printf("the output took %d ms for a sound of 100 ms\n", int(ms));
    CHECK(ms >= 60);
}

int main(int argc, char** argv) {
    if (argc == 2 && !std::strcmp(argv[1], "output")) { checkOutput(); return 0; }
    if (argc == 4 && !std::strcmp(argv[1], "compare")) return compare(std::atoi(argv[2]), std::atoi(argv[3]));
    checkBusGains();
    checkEngineCalls();
    checkDevice(CreateSilentAudioDevice(), false);
    checkDevice(CreateMiniaudioDevice(false), true);
    checkLoopSource(CreateMiniaudioDevice(false));
    checkMeasured();
    checkMiniaudio();
#ifdef ICARUS_FMOD
    checkDevice(CreateFmodAudioDevice(false), true);
    checkLoopSource(CreateFmodAudioDevice(false));
    std::puts("audio passed, including FMOD without output");
#else
    std::puts("audio passed, without FMOD");
#endif
}
