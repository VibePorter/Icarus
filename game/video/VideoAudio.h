#pragma once
#include <cstddef>
#include <cstdint>
#include <deque>
#include <string>
#include <vector>

#if defined(_WIN32) && defined(_MSC_VER)
#include <xaudio2.h>
#include <wrl/client.h>
#endif

namespace icarus::video {
// Dedicated cutscene voice, of XAudio2 on Windows and miniaudio elsewhere. Submit
// runs on the game thread. PCM buffers remain owned until the voice has finished
// reading them; destruction stops the voice.
class VideoAudio {
public:
    VideoAudio() = default;
    ~VideoAudio();
    bool open(uint32_t rate, uint32_t channels, std::string& error);
    bool submit(std::vector<int16_t>&& pcm, std::string& error);
    void setGain(float gain);
    void update();
    bool enabled() const;
    double clockSeconds() const;
    size_t pendingBuffers() const;
private:
#if defined(_WIN32) && defined(_MSC_VER)
    Microsoft::WRL::ComPtr<IXAudio2> engine;
    IXAudio2MasteringVoice* master = nullptr;
    IXAudio2SourceVoice* voice = nullptr;
    uint32_t rate = 0;
    bool comInitialized = false;
    std::deque<std::vector<int16_t>> queued;
#else
    struct Output;
    Output* output = nullptr;
#endif
};
}
