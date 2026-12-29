#pragma once
// Builds synthetic FSB4 sound banks. The bundled FMOD Ex plays them, see audio.cpp.
#include <algorithm>
#include <cstdint>
#include <cstring>
#include <vector>

enum : uint32_t { PCM8 = 0x08, PCM16 = 0x110, SIGNED = 0x100, UNSIGNED = 0x80, MPEG = 0x200, IMA = 0x400000 };

struct Bank {
    std::vector<char> data;
    uint32_t frames;
    uint32_t mode;
    uint32_t rate;
    uint32_t channels = 1;
    uint32_t flags = 0;
    uint32_t loopStart = 0, loopLast = 0; // the whole sound

    std::vector<char> bytes() const {
        std::vector<char> out(0x30 + 0x50);
        auto put = [&](size_t at, uint32_t v, int size = 4) { std::memcpy(&out[at], &v, size); };
        std::memcpy(out.data(), "FSB4", 4);
        put(4, 1);
        put(8, 0x50); // sample headers
        put(12, uint32_t(data.size()));
        put(16, 0x00040000);
        put(20, flags);
        const size_t h = 0x30;
        put(h, 0x50, 2);
        std::memcpy(&out[h + 2], "tone", 4);
        put(h + 0x20, frames);
        put(h + 0x24, uint32_t(data.size()));
        put(h + 0x28, loopStart);
        put(h + 0x2C, loopLast ? loopLast : frames - 1);
        put(h + 0x30, mode | (channels == 1 ? 0x20 : 0x40));
        put(h + 0x34, rate);
        put(h + 0x38, 255, 2); // volume
        put(h + 0x3A, 128, 2); // pan
        put(h + 0x3C, 128, 2); // priority
        put(h + 0x3E, channels, 2);
        const float distance[] = {1, 10000};
        std::memcpy(&out[h + 0x40], distance, 8);
        out.insert(out.end(), data.begin(), data.end());
        return out;
    }
};

inline std::vector<char> pcmBytes(const std::vector<int16_t>& pcm) {
    std::vector<char> out(pcm.size() * 2);
    std::memcpy(out.data(), pcm.data(), out.size());
    return out;
}

// Xbox IMA ADPCM blocks with a pseudo-random signal that stays in range. count includes all channels.
inline std::vector<char> imaBytes(uint32_t count, uint32_t channels) {
    std::vector<char> out;
    uint32_t seed = 1;
    auto random = [&] { return seed = seed * 1664525 + 1013904223, seed >> 16; };
    for (uint32_t block = 0; block < count / channels / 64; ++block) {
        for (uint32_t c = 0; c < channels; ++c) {
            const int16_t first = int16_t(random() % 8000) - 4000;
            out.push_back(char(first));
            out.push_back(char(first >> 8));
            out.push_back(char(20 + random() % 30));
            out.push_back(0);
        }
        // small codes with either sign let the step size shrink, one large code per group raises it
        for (uint32_t group = 0; group < 8; ++group)
            for (uint32_t c = 0; c < channels; ++c)
                for (int i = 0; i < 4; ++i) {
                    const uint32_t r = random();
                    const uint32_t low = i ? r & 0xB : r & 0xF, high = r >> 4 & 0xB;
                    out.push_back(char(low | high << 4));
                }
    }
    return out;
}

// Layer 3 frames at 64 kbit/s. Each granule has a few coefficients of size one, so it is a sound of a few tones.
inline std::vector<char> mp3Bytes(uint32_t frames, uint32_t rate, uint32_t channels, uint32_t alignment) {
    std::vector<char> out;
    uint32_t seed = 7, remainder = 0;
    for (uint32_t frame = 0; frame < frames; ++frame) {
        remainder += 144 * 64000 % rate;
        const bool padded = remainder >= rate;
        if (padded) remainder -= rate;
        std::vector<char> f(144 * 64000 / rate + padded);
        size_t bit = 0;
        auto put = [&](uint32_t value, int bits) {
            for (int i = bits; i--; ++bit)
                if (value >> i & 1) f[bit / 8] |= char(0x80 >> bit % 8);
        };
        put(0xFFFB, 16); // MPEG 1 layer 3 without checksum
        put(5, 4); // 64 kbit/s
        put(rate == 48000, 2);
        put(padded, 1);
        put(0, 1);
        put(channels == 1 ? 3 : 0, 2);
        put(0, 6);
        const int pairs = 20;
        uint32_t values[4][pairs][2]; // 0 is none, 1 is positive, 2 is negative
        uint32_t bits[4] = {};
        const uint32_t granules = 2 * channels;
        for (uint32_t g = 0; g < granules; ++g)
            for (int p = 0; p < pairs; ++p) {
                for (uint32_t& v : values[g][p]) {
                    seed = seed * 1664525 + 1013904223;
                    v = (seed >> 16) % 8 == 0 ? 1 + (seed >> 24 & 1) : 0;
                }
                const bool x = values[g][p][0], y = values[g][p][1];
                bits[g] += x && y ? 5 : x ? 3 : y ? 4 : 1; // Huffman table 1 with signs
            }
        put(0, 9); // no bit reservoir
        put(0, channels == 1 ? 5 : 3);
        put(0, 4 * channels); // scale factors are not shared
        for (uint32_t g = 0; g < granules; ++g) {
            put(bits[g], 12);
            put(pairs, 9);
            put(198, 8); // gain
            put(0, 4); // no scale factors
            put(0, 1); // long blocks
            for (int i = 0; i < 3; ++i) put(1, 5); // Huffman table 1
            put(3, 4);
            put(3, 3);
            put(0, 3);
        }
        for (uint32_t g = 0; g < granules; ++g)
            for (auto& pair : values[g]) {
                const bool x = pair[0], y = pair[1];
                // 1, 001, 01 and 000 for (0,0), (0,1), (1,0) and (1,1)
                if (x && y) put(0, 3); else if (x) put(1, 2); else if (y) put(1, 3); else put(1, 1);
                if (x) put(pair[0] - 1, 1);
                if (y) put(pair[1] - 1, 1);
            }
        f.resize((f.size() + alignment - 1) / alignment * alignment);
        out.insert(out.end(), f.begin(), f.end());
    }
    return out;
}
