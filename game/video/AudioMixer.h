#pragma once
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace icarus::video {
// Videos have music and effects in one stream and the speech of each language in others. This adds
// one of speech to the first. Both start together, and the slower one decides how much is ready.
class AudioMixer {
public:
    enum Track { Main, Speech };
    explicit AudioMixer(uint32_t sampleRate = 44100) : rate(sampleRate) {}
    void open(Track track, uint32_t channels, float gain) { tracks[track] = {channels, gain, true, false, {}}; }
    void expectSpeech(bool expected) { waits = expected; } // until it is open
    void add(Track track, const std::vector<int16_t>& pcm) {
        auto& t = tracks[track];
        if (t.open && !t.ended) t.pcm.insert(t.pcm.end(), pcm.begin(), pcm.end());
    }
    void end(Track track) { tracks[track].ended = true; if (track == Speech) waits = false; }
    // What is ready, in stereo
    std::vector<int16_t> take() {
        auto& main = tracks[Main]; auto& speech = tracks[Speech];
        const size_t a = main.frames(), b = speech.frames();
        if (waits && !speech.open && !main.ended) {
            if (a < 2 * size_t(rate)) return {};
            waits = false;
        }
        if (speech.open && !speech.ended && a > b + 2 * size_t(rate)) speech.ended = true; // its stream stopped
        size_t count = a;
        if (speech.open) count = main.ended && speech.ended ? std::max(a, b) : main.ended ? b : speech.ended ? a : std::min(a, b);
        std::vector<int16_t> result(count * 2);
        for (size_t i = 0; i < result.size(); ++i)
            result[i] = int16_t(std::clamp(main.sample(i) + speech.sample(i), -32768.f, 32767.f));
        main.drop(count); speech.drop(count);
        return result;
    }
private:
    struct Stream {
        uint32_t channels = 1;
        float gain = 1;
        bool open = false, ended = false;
        std::vector<int16_t> pcm;
        size_t frames() const { return pcm.size() / channels; }
        float sample(size_t i) const { // of stereo
            const size_t at = channels == 2 ? i : i / 2;
            return at < pcm.size() ? pcm[at] * gain : 0.f;
        }
        void drop(size_t count) { pcm.erase(pcm.begin(), pcm.begin() + ptrdiff_t(std::min(count * channels, pcm.size()))); }
    };
    uint32_t rate;
    bool waits = false;
    Stream tracks[2];
};
}
