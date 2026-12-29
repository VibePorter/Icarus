#pragma once
#include <array>
#include <stddef.h>
#include <stdint.h>

namespace icarus {
struct ArchiveHeader {
    uint32_t chunkSize;
    char prefix[64];
    uint32_t fileCount;
};
static_assert(sizeof(ArchiveHeader) == 72 && offsetof(ArchiveHeader, fileCount) == 68);
static_assert(alignof(ArchiveHeader) == 4);

// Same MSB-first recurrence as ArchiveFileSystem, with defined modulo arithmetic.
inline uint32_t referenceCrc(const char* data, size_t length) {
    uint32_t hash = UINT32_MAX;
    while (length--) {
        hash ^= uint32_t(static_cast<unsigned char>(*data++)) << 24;
        for (int bit = 0; bit < 8; ++bit)
            hash = (hash << 1) ^ ((hash >> 31) ? 0x04c11db7u : 0u);
    }
    return ~hash;
}

// Same polynomial as referenceCrc, advanced one byte per lookup.
inline uint32_t tableCrc(const char* data, size_t length) {
    static constexpr auto table = [] {
        std::array<uint32_t, 256> values{};
        for (uint32_t i = 0; i < values.size(); ++i) {
            uint32_t h = i << 24;
            for (int bit = 0; bit < 8; ++bit)
                h = (h << 1) ^ ((h >> 31) ? 0x04c11db7u : 0u);
            values[i] = h;
        }
        return values;
    }();
    uint32_t h = UINT32_MAX;
    for (size_t i = 0; i < length; ++i)
        h = (h << 8) ^ table[(h >> 24) ^ static_cast<unsigned char>(data[i])];
    return ~h;
}

#ifdef ICARUS_RUST
extern "C" uint32_t icarus_crc(const char*, size_t);
#endif
}
