#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace icarus::video {

// One unencrypted CRI ADX stream. Feed complete @SFA payloads in file order.
// Mono or stereo. Output is interleaved signed 16-bit PCM, owned by the caller.
class AdxDecoder {
public:
    bool open(const uint8_t* data, size_t size, std::string& error);
    bool feed(const uint8_t* data, size_t size, std::vector<int16_t>& pcm, std::string& error);
    uint32_t rate() const { return sampleRate; }
    uint32_t channels() const { return channelCount; }
    uint32_t samples() const { return decoded; }
    uint32_t totalSamples() const { return total; }
private:
    struct History { int32_t first = 0, second = 0; };
    std::array<History, 2> history{};
    uint32_t sampleRate = 0, channelCount = 0, total = 0, decoded = 0;
    int32_t coefficient1 = 0, coefficient2 = 0;
};

}
