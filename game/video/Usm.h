#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <string>
#include <utility>

namespace icarus::video {

// The gfxvideo record contains the source AVI path at offset 0x60. The PC
// archive stores the corresponding USM below design_database/videos.
bool archivePath(const void* record, size_t size, std::string& path, std::string& error);

struct Packet {
    enum Kind { Video, Audio, Subtitle, Other } kind = Other;
    uint8_t channel = 0;
    uint32_t type = 0;
    uint32_t time = 0; // CRI timestamp; the observed streams use 3000 ticks/second
    uint32_t rate = 0;
    uint64_t offset = 0;
    uint32_t size = 0;
};

// ReadAt must fill all requested bytes and remain valid until the reader is destroyed.
// A false result leaves the reader in an error state. No source bytes are retained.
class UsmReader {
public:
    using ReadAt = std::function<bool(uint64_t, void*, size_t)>;
    UsmReader(uint64_t bytes, ReadAt read) : length(bytes), readAt(std::move(read)) {}
    bool next(Packet& packet);
    bool finished() const { return position == length && failure.empty(); }
    const std::string& error() const { return failure; }
private:
    uint64_t length = 0, position = 0;
    ReadAt readAt;
    std::string failure;
};

}
