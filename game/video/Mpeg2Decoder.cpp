#include "Mpeg2Decoder.h"
#if defined(_WIN32) && defined(_MSC_VER)
#include <algorithm>
#include <cstdio>
#include <mfapi.h>
#include <mferror.h>

using Microsoft::WRL::ComPtr;
namespace icarus::video {
namespace {
bool fail(std::string& error, const char* stage, HRESULT hr) {
    char text[96];
    std::snprintf(text, sizeof text, "%s failed (0x%08lx)", stage, static_cast<unsigned long>(hr));
    error = text;
    return false;
}
bool selectOutput(IMFTransform* transform, std::string& error) {
    for (DWORD i = 0; i < 16; ++i) {
        ComPtr<IMFMediaType> type;
        if (FAILED(transform->GetOutputAvailableType(0, i, &type))) break;
        GUID subtype{};
        if (SUCCEEDED(type->GetGUID(MF_MT_SUBTYPE, &subtype)) && subtype == MFVideoFormat_NV12) {
            HRESULT hr = transform->SetOutputType(0, type.Get(), 0);
            return SUCCEEDED(hr) ? true : fail(error, "MPEG-2 output type", hr);
        }
    }
    error = "MPEG-2 decoder has no NV12 output";
    return false;
}
}

Mpeg2Decoder::~Mpeg2Decoder() {
    transform.Reset();
    if (mfStarted) MFShutdown();
    if (comInitialized) CoUninitialize();
}

bool Mpeg2Decoder::open(uint32_t w, uint32_t h, std::string& error) {
    error.clear();
    if (!w || !h || w > 1920 || h > 1088) { error = "MPEG-2 frame dimensions are unsupported"; return false; }
    width = w; height = h;
    HRESULT hr = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    if (SUCCEEDED(hr)) comInitialized = true;
    else if (hr != RPC_E_CHANGED_MODE) return fail(error, "COM initialization", hr);
    hr = MFStartup(MF_VERSION);
    if (FAILED(hr)) return fail(error, "Media Foundation initialization", hr);
    mfStarted = true;
    MFT_REGISTER_TYPE_INFO input{MFMediaType_Video, MFVideoFormat_MPEG2};
    IMFActivate** activations = nullptr; UINT32 count = 0;
    hr = MFTEnumEx(MFT_CATEGORY_VIDEO_DECODER, MFT_ENUM_FLAG_SYNCMFT | MFT_ENUM_FLAG_LOCALMFT,
                   &input, nullptr, &activations, &count);
    if (FAILED(hr)) return fail(error, "MPEG-2 decoder enumeration", hr);
    for (UINT32 i = 0; i < count && !transform; ++i) activations[i]->ActivateObject(IID_PPV_ARGS(&transform));
    for (UINT32 i = 0; i < count; ++i) activations[i]->Release();
    CoTaskMemFree(activations);
    if (!transform) { error = "no usable MPEG-2 decoder"; return false; }
    ComPtr<IMFMediaType> type;
    hr = MFCreateMediaType(&type);
    if (SUCCEEDED(hr)) hr = type->SetGUID(MF_MT_MAJOR_TYPE, MFMediaType_Video);
    if (SUCCEEDED(hr)) hr = type->SetGUID(MF_MT_SUBTYPE, MFVideoFormat_MPEG2);
    if (SUCCEEDED(hr)) hr = MFSetAttributeSize(type.Get(), MF_MT_FRAME_SIZE, w, h);
    if (SUCCEEDED(hr)) hr = transform->SetInputType(0, type.Get(), 0);
    if (FAILED(hr)) return fail(error, "MPEG-2 input type", hr);
    if (!selectOutput(transform.Get(), error)) return false;
    transform->ProcessMessage(MFT_MESSAGE_NOTIFY_BEGIN_STREAMING, 0);
    transform->ProcessMessage(MFT_MESSAGE_NOTIFY_START_OF_STREAM, 0);
    return true;
}

bool Mpeg2Decoder::drain(std::string& error) {
    MFT_OUTPUT_STREAM_INFO info{};
    HRESULT hr = transform->GetOutputStreamInfo(0, &info);
    if (FAILED(hr)) return fail(error, "MPEG-2 output info", hr);
    for (unsigned attempt = 0; attempt < 32; ++attempt) {
        ComPtr<IMFSample> sample;
        if (!(info.dwFlags & MFT_OUTPUT_STREAM_PROVIDES_SAMPLES)) {
            ComPtr<IMFMediaBuffer> buffer;
            hr = MFCreateSample(&sample);
            if (SUCCEEDED(hr)) hr = MFCreateMemoryBuffer(std::max<DWORD>(info.cbSize, width * height * 3 / 2), &buffer);
            if (SUCCEEDED(hr)) hr = sample->AddBuffer(buffer.Get());
            if (FAILED(hr)) return fail(error, "MPEG-2 output allocation", hr);
        }
        MFT_OUTPUT_DATA_BUFFER output{0, sample.Get(), 0, nullptr}; DWORD status = 0;
        hr = transform->ProcessOutput(0, 1, &output, &status);
        if (hr == MF_E_TRANSFORM_NEED_MORE_INPUT) return true;
        if (hr == MF_E_TRANSFORM_STREAM_CHANGE) {
            if (!selectOutput(transform.Get(), error)) return false;
            transform->GetOutputStreamInfo(0, &info);
            continue;
        }
        if (FAILED(hr)) return fail(error, "MPEG-2 output", hr);
        ComPtr<IMFSample> produced;
        produced.Attach(output.pSample);
        if (output.pSample == sample.Get()) sample.Detach();
        if (!produced) { error = "MPEG-2 decoder returned no frame"; return false; }
        ComPtr<IMFMediaBuffer> bytes;
        hr = produced->ConvertToContiguousBuffer(&bytes);
        if (FAILED(hr)) return fail(error, "MPEG-2 frame buffer", hr);
        DWORD length = 0; bytes->GetCurrentLength(&length);
        if (length != width * height * 3 / 2) { error = "MPEG-2 frame layout differs from NV12"; return false; }
        BYTE* source = nullptr; DWORD capacity = 0;
        hr = bytes->Lock(&source, &capacity, &length);
        if (FAILED(hr)) return fail(error, "MPEG-2 frame lock", hr);
        VideoFrame frame; frame.width = width; frame.height = height;
        produced->GetSampleTime(&frame.time);
        frame.nv12.assign(source, source + length);
        bytes->Unlock();
        auto where = std::upper_bound(ready.begin(), ready.end(), frame.time,
            [](int64_t time, const VideoFrame& item) { return time < item.time; });
        ready.insert(where, std::move(frame));
    }
    return true;
}

bool Mpeg2Decoder::feed(const uint8_t* data, size_t size, int64_t time, std::string& error) {
    if (!transform || !data || !size || size > 16 * 1024 * 1024) { error = "invalid MPEG-2 packet"; return false; }
    ComPtr<IMFSample> sample; ComPtr<IMFMediaBuffer> buffer;
    HRESULT hr = MFCreateSample(&sample);
    if (SUCCEEDED(hr)) hr = MFCreateMemoryBuffer(DWORD(size), &buffer);
    if (FAILED(hr)) return fail(error, "MPEG-2 input allocation", hr);
    BYTE* target = nullptr; DWORD capacity = 0, length = 0;
    hr = buffer->Lock(&target, &capacity, &length);
    if (FAILED(hr)) return fail(error, "MPEG-2 input lock", hr);
    std::copy(data, data + size, target);
    buffer->Unlock(); buffer->SetCurrentLength(DWORD(size)); sample->AddBuffer(buffer.Get());
    sample->SetSampleTime(time); sample->SetSampleDuration(10000000 / 30);
    hr = transform->ProcessInput(0, sample.Get(), 0);
    if (hr == MF_E_NOTACCEPTING) {
        if (!drain(error)) return false;
        hr = transform->ProcessInput(0, sample.Get(), 0);
    }
    if (FAILED(hr)) return fail(error, "MPEG-2 input", hr);
    return drain(error);
}

bool Mpeg2Decoder::finish(std::string& error) {
    if (!transform) return true;
    HRESULT hr = transform->ProcessMessage(MFT_MESSAGE_NOTIFY_END_OF_STREAM, 0);
    if (SUCCEEDED(hr)) hr = transform->ProcessMessage(MFT_MESSAGE_COMMAND_DRAIN, 0);
    return SUCCEEDED(hr) ? drain(error) : fail(error, "MPEG-2 drain", hr);
}
}
#else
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
#endif
