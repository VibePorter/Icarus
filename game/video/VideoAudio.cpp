#include "VideoAudio.h"
#include <algorithm>
#include <cstdlib>
#include <cstdio>
#include <cstring>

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
