#include "MovieFile.h"
#include <cstring>
#include <limits>
#include <memory>
#include <utility>
#include "libdeflate/libdeflate.h"

namespace icarus::movie {
namespace {
uint16_t u16(const uint8_t* p) { return p[0] | (uint16_t(p[1]) << 8); }
uint32_t u32(const uint8_t* p) {
    return p[0] | (uint32_t(p[1]) << 8) | (uint32_t(p[2]) << 16) | (uint32_t(p[3]) << 24);
}
struct Bits {
    const std::vector<uint8_t>& bytes;
    size_t bit = 64;
    bool take(unsigned count, uint32_t& value) {
        if (count > 32 || bit > bytes.size() * 8 || count > bytes.size() * 8 - bit) return false;
        value = 0;
        for (unsigned i = 0; i < count; ++i, ++bit)
            value = (value << 1) | ((bytes[bit / 8] >> (7 - bit % 8)) & 1);
        return true;
    }
};
bool tags(MovieFile& file, size_t begin, size_t end, unsigned depth,
          const Limits& limits, std::string& error) {
    if (depth > limits.maxDepth) { error = "sprite nesting limit"; return false; }
    size_t pos = begin;
    while (pos < end) {
        if (end - pos < 2) { error = "truncated tag header"; return false; }
        uint16_t header = u16(file.bytes.data() + pos);
        pos += 2;
        size_t length = header & 63;
        const uint16_t code = header >> 6;
        if (length == 63) {
            if (end - pos < 4) { error = "truncated long tag header"; return false; }
            length = u32(file.bytes.data() + pos);
            pos += 4;
        }
        if (length > end - pos) { error = "tag exceeds containing timeline"; return false; }
        if (file.tags.size() >= limits.maxTags) { error = "tag count limit"; return false; }
        file.tags.push_back({code, pos, length, depth});
        if (code == 0) {
            if (length || pos != end) { error = "invalid End tag or trailing timeline bytes"; return false; }
            return true;
        }
        if (code == 39) {
            if (length < 4) { error = "truncated sprite"; return false; }
            if (!tags(file, pos + 4, pos + length, depth + 1, limits, error)) return false;
        }
        pos += length;
    }
    error = "timeline has no End tag";
    return false;
}
}
bool hasSignature(const void* data, size_t size) {
    if (!data || size < 3) return false;
    const auto* p = static_cast<const uint8_t*>(data);
    return !std::memcmp(p, "FWS", 3) || !std::memcmp(p, "CWS", 3) ||
           !std::memcmp(p, "GFX", 3) || !std::memcmp(p, "CFX", 3);
}
bool read(const void* data, size_t size, MovieFile& output, std::string& error, Limits limits) {
    error.clear();
    auto fail = [&](const char* reason) { error = reason; return false; };
    if (!data || size < 8) return fail("missing movie header");
    if (size > limits.maxBytes) return fail("input size limit");
    const auto* p = static_cast<const uint8_t*>(data);
    MovieFile file;
    if (!hasSignature(p, size)) {
        if (size < 12 || !hasSignature(p + 4, size - 4)) return fail("unsupported signature");
        const size_t movieSize = u32(p);
        if (movieSize < 8 || movieSize > size - 4) return fail("container length mismatch");
        file.containerPadding=(4-movieSize%4)%4;
        file.containerTail.assign(p + 4 + movieSize, p + size);
        p += 4;
        size = movieSize;
    }
    const size_t declared = u32(p + 4);
    if (size > limits.maxBytes || declared > limits.maxBytes || declared < 12 ||
        size > std::numeric_limits<unsigned>::max() || declared > std::numeric_limits<unsigned>::max() ||
        declared > std::numeric_limits<size_t>::max() / 8)
        return fail("movie size limit or invalid declared length");
    file.version = p[3];
    file.gfx = p[1] == 'F';
    file.bytes.resize(declared);
    std::memcpy(file.bytes.data(), p, 8);
    if (p[0] == 'C') {
        const std::unique_ptr<libdeflate_decompressor, decltype(&libdeflate_free_decompressor)>
            decompressor(libdeflate_alloc_decompressor(), libdeflate_free_decompressor);
        if (!decompressor) return fail("inflate initialization failed");
        // Without a place for the actual output size it has to be the given one
        size_t used = 0;
        if (libdeflate_zlib_decompress_ex(decompressor.get(), p + 8, size - 8, file.bytes.data() + 8,
                declared - 8, &used, nullptr) != LIBDEFLATE_SUCCESS || used != size - 8)
            return fail("invalid compressed movie or length mismatch");
    } else {
        if (declared != size) return fail("uncompressed movie length mismatch");
        std::memcpy(file.bytes.data() + 8, p + 8, size - 8);
    }
    file.bytes[0] = file.gfx ? 'G' : 'F';
    Bits bits{file.bytes};
    uint32_t count;
    if (!bits.take(5, count) || !count || count > 31) return fail("invalid RECT bit width");
    for (auto& coordinate : file.bounds) {
        uint32_t value;
        if (!bits.take(count, value)) return fail("truncated RECT");
        coordinate = static_cast<int32_t>(value & (1u << (count - 1))
            ? int64_t(value) - (int64_t(1) << count) : value);
    }
    if (file.bounds[0] > file.bounds[1] || file.bounds[2] > file.bounds[3]) return fail("inverted RECT");
    size_t pos = (bits.bit + 7) / 8;
    if (declared - pos < 4) return fail("truncated frame header");
    file.frameRate = u16(file.bytes.data() + pos);
    file.frameCount = u16(file.bytes.data() + pos + 2);
    if (!tags(file, pos + 4, declared, 0, limits, error)) return false;
    output = std::move(file);
    return true;
}
}
