#include "Mpeg2Decoder.h"
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#define PL_MPEG_IMPLEMENTATION
#include "3rdParty/pl_mpeg/pl_mpeg.h"

// The videos have MPEG-1 syntax, but were encoded with more precise DC coefficients than it
// allows. The encoder says so in the user data: "IDCPREC", 0, then the size and the value as eight
// hexadecimal digits each. The value counts like intra_dc_precision of MPEG-2, 0 is 8 bits.
namespace icarus::video {
namespace {
int intraDcBits(const uint8_t* data, size_t size) {
    static constexpr char name[] = "IDCPREC"; // with the 0
    const uint8_t* end = data + size;
    const uint8_t* found = std::search(data, end, name, name + sizeof name);
    if (size_t(end - found) < sizeof name + 16) return 8;
    char value[9] {};
    std::memcpy(value, found + sizeof name + 8, 8);
    return 8 + int(std::min(std::strtoul(value, nullptr, 16), 3ul));
}
void copyPlanes(const plm_frame_t& from, VideoFrame& to) {
    // The planes of the decoder are whole macroblocks, so they can be larger than the picture
    const size_t w = to.width, h = to.height;
    to.nv12.resize(w * h * 3 / 2);
    uint8_t* out = to.nv12.data();
    for (size_t y = 0; y < h; ++y, out += w)
        std::memcpy(out, from.y.data + y * from.y.width, w);
    for (size_t y = 0; y < h / 2; ++y, out += w)
        for (size_t x = 0; x < w / 2; ++x) {
            out[2 * x] = from.cb.data[y * from.cb.width + x];
            out[2 * x + 1] = from.cr.data[y * from.cr.width + x];
        }
}
}

Mpeg2Decoder::~Mpeg2Decoder() {
    if (video) plm_video_destroy(video); // and the buffer
    else if (buffer) plm_buffer_destroy(buffer);
}

bool Mpeg2Decoder::open(uint32_t w, uint32_t h, std::string& error) {
    error.clear();
    if (!w || !h || w > 1920 || h > 1088 || w % 2 || h % 2) { error = "MPEG frame dimensions are unsupported"; return false; }
    if (buffer) { error = "MPEG decoder is already open"; return false; }
    width = w; height = h;
    buffer = plm_buffer_create_for_appending(1024 * 1024);
    return true;
}

bool Mpeg2Decoder::drain(std::string&) {
    // Frames come in the order they are shown, packets in the order they are decoded. Both are
    // evenly spaced, so the first frame gets the first time.
    while (!times.empty()) {
        const plm_frame_t* decoded = plm_video_decode(video);
        if (!decoded) break;
        VideoFrame frame;
        frame.width = width; frame.height = height;
        frame.time = times.front(); times.pop_front();
        copyPlanes(*decoded, frame);
        ready.push_back(std::move(frame));
    }
    return true;
}

bool Mpeg2Decoder::feed(const uint8_t* data, size_t size, int64_t time, std::string& error) {
    if (!buffer || !data || !size || size > 16 * 1024 * 1024) { error = "invalid MPEG packet"; return false; }
    plm_buffer_write(buffer, const_cast<uint8_t*>(data), size);
    if (!video) {
        video = plm_video_create_with_buffer(buffer, true);
        if (plm_video_get_width(video) != int(width) || plm_video_get_height(video) != int(height)) {
            error = "MPEG sequence header is invalid"; return false;
        }
        plm_video_set_intra_dc_bits(video, intraDcBits(data, size));
    }
    times.push_back(time);
    return drain(error);
}

bool Mpeg2Decoder::finish(std::string& error) {
    if (!video) return true;
    plm_buffer_signal_end(buffer);
    return drain(error);
}
}
