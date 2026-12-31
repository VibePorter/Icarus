#include "AdxDecoder.h"
#include <algorithm>
#include <cmath>

namespace icarus::video {
namespace {
uint16_t be16(const uint8_t* p) { return uint16_t(p[0]) << 8 | p[1]; }
uint32_t be32(const uint8_t* p) { return uint32_t(be16(p)) << 16 | be16(p + 2); }
}

bool AdxDecoder::open(const uint8_t* data, size_t size, std::string& error) {
    error.clear();
    if (!data || size < 24 || be16(data) != 0x8000 || data[4] != 3 ||
        data[5] != 18 || data[6] != 4 || !data[7] || data[7] > 2 || data[19] != 0) {
        error = "unsupported ADX header"; return false;
    }
    const uint32_t headerSize = uint32_t(be16(data + 2)) + 4;
    if (headerSize != size || headerSize < 32 ||
        std::string(reinterpret_cast<const char*>(data + size - 6), 6) != "(c)CRI") {
        error = "ADX header length or signature is invalid"; return false;
    }
    const uint32_t frequency = be32(data + 8), count = be32(data + 12);
    const uint16_t cutoff = be16(data + 16);
    if (frequency < 8000 || frequency > 96000 || !count || cutoff < 100 || cutoff >= frequency / 2) {
        error = "ADX sample format is invalid"; return false;
    }
    const double z = std::cos(6.283185307179586 * cutoff / frequency);
    const double a = std::sqrt(2.0) - z, b = std::sqrt(2.0) - 1.0;
    const double c = (a - std::sqrt((a + b) * (a - b))) / b;
    coefficient1 = int32_t(std::floor(c * 8192));
    coefficient2 = int32_t(std::floor(c * c * -4096));
    for (unsigned ch = 0; ch < 2; ++ch) {
        history[ch].first = int16_t(be16(data + 24 + ch * 4));
        history[ch].second = int16_t(be16(data + 26 + ch * 4));
    }
    sampleRate = frequency; channelCount = data[7]; total = count; decoded = 0;
    return true;
}

bool AdxDecoder::feed(const uint8_t* data, size_t size, std::vector<int16_t>& pcm, std::string& error) {
    pcm.clear(); error.clear();
    if (sampleRate && data && size == 18 && be16(data) == 0x8001)
        return decoded == total ? true : (error = "ADX ended before its declared samples", false);
    if (!sampleRate || !data || !size || size > 1024 * 1024 || size % (18 * channelCount)) {
        error = "ADX frame payload is invalid"; return false;
    }
    const size_t groups = size / (18 * channelCount);
    if (groups > (uint64_t(total) - decoded + 31) / 32) {
        error = "ADX frame count exceeds header"; return false;
    }
    pcm.reserve(std::min<size_t>(groups * 32, total - decoded) * channelCount);
    for (size_t group = 0; group < groups; ++group) {
        int16_t samples[2][32]{};
        for (unsigned ch = 0; ch < channelCount; ++ch) {
            const uint8_t* frame = data + (group * channelCount + ch) * 18;
            const int32_t scale = be16(frame) + 1;
            if (scale > 0x2000) { error = "ADX frame scale is invalid"; pcm.clear(); return false; }
            auto& h = history[ch];
            for (unsigned i = 0; i < 32; ++i) {
                const int nibble = i & 1 ? frame[2 + i / 2] & 15 : frame[2 + i / 2] >> 4;
                const int signedNibble = nibble < 8 ? nibble : nibble - 16;
                const int predicted = (coefficient1 * h.first + coefficient2 * h.second) >> 12;
                const int value = std::clamp(predicted + signedNibble * scale, -32768, 32767);
                h.second = h.first; h.first = value;
                samples[ch][i] = int16_t(value);
            }
        }
        const unsigned keep = std::min<uint32_t>(32, total - decoded);
        for (unsigned i = 0; i < keep; ++i)
            for (unsigned ch = 0; ch < channelCount; ++ch) pcm.push_back(samples[ch][i]);
        decoded += keep;
    }
    return true;
}
}
