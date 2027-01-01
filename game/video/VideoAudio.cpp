#include "VideoAudio.h"
#include <algorithm>
#include <cstdlib>
#include <cstdio>
#include <cstring>
#ifndef _WIN32
#include "config.h"
#if ENABLE_MINIAUDIO
#include <memory>
#include <mutex>
#include "3rdParty/miniaudio/miniaudio.h" // implemented in cdcSound/MiniaudioDevice.cpp
#endif
#endif

namespace icarus::video {
#if defined(_WIN32) && defined(_MSC_VER)
VideoAudio::~VideoAudio() {
    if (voice) voice->DestroyVoice();
    if (master) master->DestroyVoice();
    engine.Reset();
    if (comInitialized) CoUninitialize();
}
bool VideoAudio::enabled() const { return voice != nullptr; }
void VideoAudio::setGain(float gain) { if (voice) voice->SetVolume(std::clamp(gain, 0.f, 1.f)); }
bool VideoAudio::open(uint32_t rate, uint32_t channels, std::string& error) {
    error.clear();
    // The silent backend is used by accelerated tests and has no output device.
    const char* selected = std::getenv("ICARUS_AUDIO");
    if ((selected && std::strcmp(selected, "silent") == 0) ||
        (std::getenv("ICARUS_VIDEO_SMOKE") && !std::getenv("ICARUS_VIDEO_AUDIO_SMOKE"))) return true;
    if (rate < 8000 || rate > 96000 || !channels || channels > 2) { error = "unsupported cutscene PCM format"; return false; }
    auto failed = [&](const char* stage, HRESULT hr) {
        char message[96];
        std::snprintf(message, sizeof message, "%s failed (0x%08lx)", stage, static_cast<unsigned long>(hr));
        error = message; return false;
    };
    HRESULT hr = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    if (SUCCEEDED(hr)) comInitialized = true;
    else if (hr != RPC_E_CHANGED_MODE) return failed("COM initialization", hr);
    hr = XAudio2Create(&engine, 0, XAUDIO2_DEFAULT_PROCESSOR);
    if (FAILED(hr)) return failed("XAudio2Create", hr);
    hr = engine->CreateMasteringVoice(&master);
    if (FAILED(hr)) return failed("CreateMasteringVoice", hr);
    WAVEFORMATEX format{};
    format.wFormatTag = WAVE_FORMAT_PCM;
    format.nChannels = WORD(channels);
    format.nSamplesPerSec = rate;
    format.wBitsPerSample = 16;
    format.nBlockAlign = WORD(channels * 2);
    format.nAvgBytesPerSec = rate * format.nBlockAlign;
    hr = engine->CreateSourceVoice(&voice, &format);
    if (FAILED(hr)) return failed("CreateSourceVoice", hr);
    hr = voice->Start();
    if (FAILED(hr)) return failed("XAudio2 Start", hr);
    this->rate = rate;
    return true;
}
void VideoAudio::update() {
    if (!voice) return;
    XAUDIO2_VOICE_STATE state{};
    voice->GetState(&state);
    while (queued.size() > state.BuffersQueued) queued.pop_front();
}
bool VideoAudio::submit(std::vector<int16_t>&& pcm, std::string& error) {
    error.clear();
    if (pcm.empty()) return true;
    if (!voice) return true; // silent test backend
    update();
    if (queued.size() >= XAUDIO2_MAX_QUEUED_BUFFERS) { error = "cutscene audio queue is full"; return false; }
    queued.push_back(std::move(pcm));
    XAUDIO2_BUFFER buffer{};
    buffer.AudioBytes = UINT32(queued.back().size() * sizeof(int16_t));
    buffer.pAudioData = reinterpret_cast<const BYTE*>(queued.back().data());
    const HRESULT hr = voice->SubmitSourceBuffer(&buffer);
    if (FAILED(hr)) { queued.pop_back(); error = "cutscene audio submission failed"; return false; }
    return true;
}
double VideoAudio::clockSeconds() const {
    if (!voice) return 0;
    XAUDIO2_VOICE_STATE state{};
    voice->GetState(&state);
    return double(state.SamplesPlayed) / rate;
}
size_t VideoAudio::pendingBuffers() const { return queued.size(); }
#elif !defined(_WIN32) && ENABLE_MINIAUDIO
struct VideoAudio::Output {
    static constexpr size_t maxQueued = 64; // like XAudio2
    ma_device device;
    uint32_t rate = 0, channels = 0;
    std::mutex mutex; // for what follows, which the thread of the device uses too
    std::deque<std::vector<int16_t>> queued;
    size_t finished = 0; // buffers at the front that were played, freed by the game thread
    size_t position = 0; // in the buffer after those, in samples
    uint64_t played = 0; // frames

    void fill(int16_t* out, size_t samples) { // out is silent already
        std::lock_guard lock(mutex);
        while (samples && finished < queued.size()) {
            const auto& pcm = queued[finished];
            const size_t count = std::min(samples, pcm.size() - position);
            std::copy_n(pcm.data() + position, count, out);
            out += count; samples -= count;
            position += count; played += count / channels;
            if (position == pcm.size()) { ++finished; position = 0; }
        }
    }
};
VideoAudio::~VideoAudio() {
    if (!output) return;
    ma_device_uninit(&output->device); // waits for its thread
    delete output;
}
bool VideoAudio::enabled() const { return output != nullptr; }
void VideoAudio::setGain(float gain) { if (output) ma_device_set_master_volume(&output->device, std::clamp(gain, 0.f, 1.f)); }
bool VideoAudio::open(uint32_t rate, uint32_t channels, std::string& error) {
    error.clear();
    // The silent backend is used by accelerated tests and has no output device.
    const char* selected = std::getenv("ICARUS_AUDIO");
    if ((selected && std::strcmp(selected, "silent") == 0) ||
        (std::getenv("ICARUS_VIDEO_SMOKE") && !std::getenv("ICARUS_VIDEO_AUDIO_SMOKE"))) return true;
    if (rate < 8000 || rate > 96000 || !channels || channels > 2) { error = "unsupported cutscene PCM format"; return false; }
    if (output) { error = "cutscene audio is already open"; return false; }
    auto opened = std::make_unique<Output>();
    opened->rate = rate; opened->channels = channels;
    ma_device_config config = ma_device_config_init(ma_device_type_playback);
    config.playback.format = ma_format_s16;
    config.playback.channels = channels; // converted if the hardware differs
    config.sampleRate = rate;
    config.pUserData = opened.get();
    config.dataCallback = [](ma_device* device, void* out, const void*, ma_uint32 frames) {
        auto* self = static_cast<Output*>(device->pUserData);
        self->fill(static_cast<int16_t*>(out), size_t(frames) * self->channels);
    };
    ma_result result = ma_device_init(nullptr, &config, &opened->device);
    if (result == MA_SUCCESS) {
        result = ma_device_start(&opened->device);
        if (result != MA_SUCCESS) ma_device_uninit(&opened->device);
    }
    if (result != MA_SUCCESS) {
        error = std::string("miniaudio failed: ") + ma_result_description(result);
        return false;
    }
    output = opened.release();
    return true;
}
void VideoAudio::update() {
    if (!output) return;
    std::lock_guard lock(output->mutex);
    for (; output->finished; --output->finished) output->queued.pop_front();
}
bool VideoAudio::submit(std::vector<int16_t>&& pcm, std::string& error) {
    error.clear();
    if (pcm.empty()) return true;
    if (!output) return true; // silent test backend
    update();
    if (pcm.size() % output->channels) { error = "incomplete cutscene audio frame"; return false; }
    std::lock_guard lock(output->mutex);
    if (output->queued.size() >= Output::maxQueued) { error = "cutscene audio queue is full"; return false; }
    output->queued.push_back(std::move(pcm));
    return true;
}
double VideoAudio::clockSeconds() const {
    if (!output) return 0;
    std::lock_guard lock(output->mutex);
    return double(output->played) / output->rate;
}
size_t VideoAudio::pendingBuffers() const {
    if (!output) return 0;
    std::lock_guard lock(output->mutex);
    return output->queued.size() - output->finished;
}
#else
VideoAudio::~VideoAudio() = default;
bool VideoAudio::enabled() const { return false; }
void VideoAudio::setGain(float) {}
bool VideoAudio::open(uint32_t, uint32_t, std::string& error) { error = "cutscene audio is unavailable"; return false; }
void VideoAudio::update() {}
bool VideoAudio::submit(std::vector<int16_t>&&, std::string&) { return true; }
double VideoAudio::clockSeconds() const { return 0; }
size_t VideoAudio::pendingBuffers() const { return 0; }
#endif
}
