#include "Usm.h"
#include <algorithm>
#include <cctype>
#include <cstring>

namespace icarus::video {
namespace {
uint32_t be32(const uint8_t* p) {
    return uint32_t(p[0]) << 24 | uint32_t(p[1]) << 16 | uint32_t(p[2]) << 8 | p[3];
}
}

bool archivePath(const void* record, size_t size, std::string& path, std::string& error) {
    path.clear(); error.clear();
    if (!record || size < 0xd0) { error = "gfxvideo record is missing or short"; return false; }
    const auto* begin = static_cast<const char*>(record) + 0x60;
    const auto* end = static_cast<const char*>(std::memchr(begin, 0, 0x70));
    if (!end || end == begin) { error = "gfxvideo path is unterminated or empty"; return false; }
    std::string relative(begin, end);
    for (char& c : relative) {
        if (c == '/') c = '\\';
        if (static_cast<unsigned char>(c) < 32 || static_cast<unsigned char>(c) > 126) {
            error = "gfxvideo path contains an invalid byte"; return false;
        }
    }
    if (relative.front() == '\\' || relative.find(':') != std::string::npos ||
        relative.find("..") != std::string::npos || relative.size() < 5) {
        error = "gfxvideo path is not relative"; return false;
    }
    std::string extension = relative.substr(relative.size() - 4);
    std::transform(extension.begin(), extension.end(), extension.begin(), [](unsigned char c) { return char(std::tolower(c)); });
    if (extension != ".avi") { error = "gfxvideo source is not an AVI"; return false; }
    relative.replace(relative.size() - 4, 4, ".usm");
    path = "pc-w\\design_database\\videos\\" + relative;
    return true;
}

bool UsmReader::next(Packet& packet) {
    packet = {};
    if (!failure.empty() || position == length) return false;
    if (!readAt) { failure = "USM source is missing"; return false; }
    if (position > length || length - position < 32) { failure = "truncated USM chunk"; return false; }
    uint8_t header[32];
    if (!readAt(position, header, sizeof header)) { failure = "USM chunk read failed"; return false; }
    const uint32_t size = be32(header + 4);
    if (size < 24 || uint64_t(size) + 8 > length - position) {
        failure = "USM chunk length is out of bounds"; return false;
    }
    const uint64_t chunk = position;
    position += uint64_t(size) + 8;
    const bool main = std::memcmp(header, "CRID", 4) == 0;
    const bool video = std::memcmp(header, "@SFV", 4) == 0;
    const bool audio = std::memcmp(header, "@SFA", 4) == 0;
    const bool subtitles = std::memcmp(header, "@SBT", 4) == 0;
    // Others, such as the cue points "@CUE" of six retail videos, are passed as Other
    if (!main && header[0] != '@') { failure = "unknown USM chunk"; return false; }
    packet.kind = video ? Packet::Video : audio ? Packet::Audio : subtitles ? Packet::Subtitle : Packet::Other;
    packet.channel = header[12];
    packet.type = be32(header + 12) & 0x00ffffff; // channel in the top byte
    packet.time = be32(header + 16);
    packet.rate = be32(header + 20);
    packet.offset = chunk + 32;
    packet.size = size - 24;
    if ((video || audio) && packet.type == 0) {
        const uint32_t leading = video ? 64 : 0;
        const uint32_t trailing = header[11];
        if (packet.size < leading || packet.size - leading < trailing) {
            failure = "USM media padding is out of bounds"; return false;
        }
        packet.offset += leading;
        packet.size -= leading + trailing;
    }
    return true;
}

}
