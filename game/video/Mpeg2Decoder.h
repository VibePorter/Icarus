#pragma once
#include <cstddef>
#include <cstdint>
#include <deque>
#include <string>
#include <vector>

#if defined(_WIN32) && defined(_MSC_VER)
#include <mftransform.h>
#include <wrl/client.h>
#else
struct plm_buffer_t; // 3rdParty/pl_mpeg
struct plm_video_t;
#endif

namespace icarus::video {

struct VideoFrame {
    uint32_t width = 0, height = 0;
    int64_t time = 0; // 100 ns units
    std::vector<uint8_t> nv12;
};

class Mpeg2Decoder {
public:
    Mpeg2Decoder() = default;
    ~Mpeg2Decoder();
    bool open(uint32_t width, uint32_t height, std::string& error);
    bool feed(const uint8_t* bytes, size_t size, int64_t time, std::string& error);
    bool finish(std::string& error);
    std::deque<VideoFrame>& frames() { return ready; }
private:
    bool drain(std::string& error);
    uint32_t width = 0, height = 0;
    std::deque<VideoFrame> ready;
#if defined(_WIN32) && defined(_MSC_VER)
    Microsoft::WRL::ComPtr<IMFTransform> transform;
    bool comInitialized = false, mfStarted = false;
#else
    plm_buffer_t* buffer = nullptr; // owned by video once that exists
    plm_video_t* video = nullptr;
    std::deque<int64_t> times; // of the packets whose frames are still to come
#endif
};

}
