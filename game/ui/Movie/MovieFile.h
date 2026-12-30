#pragma once
#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace icarus::movie {
struct Limits {
    size_t maxBytes = 32 * 1024 * 1024;
    size_t maxTags = 200000;
    unsigned maxDepth = 64;
};
struct Tag {
    uint16_t code;
    size_t offset, size; // Payload range in MovieFile::bytes, including nested tags.
    unsigned depth;
};
struct MovieFile {
    uint8_t version = 0;
    std::array<int32_t, 4> bounds{}; // xmin, xmax, ymin, ymax in twips.
    uint16_t frameRate = 0; // 8.8 fixed point.
    uint16_t frameCount = 0;
    bool gfx = false;
    std::vector<uint8_t> bytes; // Decompressed file; no engine pointers.
    size_t containerPadding=1; // bytes to the aligned resource count; legacy fixtures default to one
    std::vector<uint8_t> containerTail; // Engine metadata after the length-delimited movie; opaque for now.
    std::vector<Tag> tags;
};
// Accepts raw FWS/CWS/GFX/CFX or the game's length-prefixed movie plus metadata.
// Copies input. On failure, leaves output unchanged and describes the error.
bool read(const void* data, size_t size, MovieFile& output, std::string& error,
          Limits limits = {});
bool hasSignature(const void* data, size_t size);
}
