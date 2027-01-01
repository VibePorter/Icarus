#include "VideoPlayer.h"
#include "config.h"
#if defined(_WIN32) && defined(_MSC_VER) && ENABLE_IMGUI
#define NOMINMAX
#include "Mpeg2Decoder.h"
#include "AdxDecoder.h"
#include "AudioMixer.h"
#include "VideoAudio.h"
#include "VideoClock.h"
#include "Usm.h"
#include "cdcFile/ArchiveFileSystem.h"
#include "cdcFile/FileHelpers.h"
#include "cdcFile/FileUserBufferReceiver.h"
#include "cdcResource/DTPTypes.h"
#include "cdcSound/AudioMix.h"
#include "game/dtp/gfxvideo.h"
#include "game/ui/FrameImages.h"
#include "imgui/imgui.h"
#include <d3d11.h>
#include <wrl/client.h>
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstdio>
#include <cstring>
#include <deque>
#include <memory>
#include <vector>

using Microsoft::WRL::ComPtr;
namespace icarus::video {
namespace {
constexpr uint32_t bootVideo = UINT32_MAX;
struct State {
    ComPtr<ID3D11DeviceContext> context;
    ComPtr<ID3D11Device> device;
    ComPtr<ID3D11Texture2D> texture;
    ComPtr<ID3D11ShaderResourceView> view;
    std::unique_ptr<cdc::File> source;
    std::unique_ptr<UsmReader> packets;
    std::unique_ptr<Mpeg2Decoder> decoder;
    std::unique_ptr<AdxDecoder> adx, speech;
    AudioMixer mixer;
    unsigned speechChannel = 0; // of the file, 0 for none
    float mainGain = 1, speechGain = 1;
    bool inMovie = false;
    std::unique_ptr<VideoAudio> audio;
    std::deque<Event> events;
    std::string path, error;
    uint32_t id = 0, width = 0, height = 0;
    VideoClock clock;
    double lastFrame = 0;
    bool ended = false, started = false, soundFailed = false, subtitleReported = false, firstShown = false;
	bool readbackDone = false;

    bool read(uint64_t at, void* dst, size_t count) {
        auto* fs = cdc::getDefaultFileSystem();
        if (!source || count > UINT32_MAX || at > UINT32_MAX) return false;
        auto* receiver = cdc::FileUserBufferReceiver::create(dst);
        auto* request = source->createRequest(receiver, path.c_str(), uint32_t(at));
        if (!request) { delete receiver; return false; }
        request->setReadAmount(uint32_t(count));
        request->submit(cdc::FileRequest::NORMAL);
        fs->processUntil(request);
        const bool ok = request->getCompletionStatus() == 3;
        request->decrRefCount();
        return ok;
    }
    void releaseVideo() {
        audio.reset(); adx.reset(); speech.reset(); source.reset(); packets.reset(); decoder.reset(); texture.Reset(); view.Reset();
        id = width = height = 0; clock = {}; lastFrame = 0;
        ended = started = soundFailed = subtitleReported = firstShown = readbackDone = inMovie = false;
        speechChannel = 0; mainGain = speechGain = 1; mixer = AudioMixer();
    }
    bool tellsGraphs() const { return id && id != bootVideo && !inMovie; }
    // Retail plays channel 0 and the one after the number of the language, see 0x812A90
    void chooseSound(const dtp::GfxVideo& video) {
        constexpr uint32_t english = 0; // TODO: other languages
        for (uint32_t i = 0; i < video.numTracks; ++i) {
            const auto& track = video.tracks[i];
            if (!track.isSpeech) mainGain = track.volume;
            else if (track.language == english) { speechChannel = english + 1; speechGain = track.volume; }
        }
        for (float* gain : {&mainGain, &speechGain}) if (!(*gain >= 0 && *gain <= 4)) *gain = 1;
    }
    void loseSpeech(const std::string& reason) {
        std::fprintf(stderr, "Video %x: no speech: %s\n", id, reason.c_str());
        error.clear(); mixer.end(AudioMixer::Speech); speech.reset(); speechChannel = 0;
    }
    bool submitSound() { return !audio || audio->submit(mixer.take(), error); }
    void fail(const std::string& reason) {
        error = reason;
        std::fprintf(stderr, "Video %x: %s\n", id, error.c_str());
        // Graphs wait for these. A video that cannot be shown counts as over.
        if (tellsGraphs()) {
            if (!started) events.push_back({id, 0}); // VideoStarted
            events.push_back({id, 1}); // VideoEnded
        }
        releaseVideo();
    }
    // Retail sends VideoSkipped (0x814A81), and VideoEnded for every video that
    // goes away (0x813D46). Most graphs only wait for the second.
    void stop() {
        std::fprintf(stderr, "Video %x: skipped at %.3f s\n", id, clock.seconds());
        if (tellsGraphs()) {
            events.push_back({id, 2});
            events.push_back({id, 1});
        }
        releaseVideo();
    }
    void loseSound() {
        std::fprintf(stderr, "Video %x: %s; continuing without sound\n", id, error.c_str());
        error.clear(); audio.reset(); soundFailed = true;
    }
    bool showFrame(const VideoFrame& frame) {
        if (!texture) {
            D3D11_TEXTURE2D_DESC desc{};
            desc.Width = frame.width; desc.Height = frame.height;
            desc.MipLevels = desc.ArraySize = 1;
            desc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
            desc.SampleDesc.Count = 1;
            desc.Usage = D3D11_USAGE_DYNAMIC;
            desc.BindFlags = D3D11_BIND_SHADER_RESOURCE;
            desc.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
            HRESULT hr = device->CreateTexture2D(&desc, nullptr, &texture);
            if (SUCCEEDED(hr)) hr = device->CreateShaderResourceView(texture.Get(), nullptr, &view);
            if (FAILED(hr)) return false;
        }
        D3D11_MAPPED_SUBRESOURCE mapped{};
        if (FAILED(context->Map(texture.Get(), 0, D3D11_MAP_WRITE_DISCARD, 0, &mapped))) return false;
        const unsigned w = frame.width, h = frame.height;
        const uint8_t* yPlane = frame.nv12.data();
        const uint8_t* uvPlane = yPlane + size_t(w) * h;
        auto clip = [](int v) { return uint8_t(std::clamp(v, 0, 255)); };
        for (unsigned y = 0; y < h; ++y) {
            auto* dst = static_cast<uint8_t*>(mapped.pData) + size_t(y) * mapped.RowPitch;
            for (unsigned x = 0; x < w; ++x) {
                const int lum = std::max(0, int(yPlane[size_t(y) * w + x]) - 16);
                const size_t chroma = size_t(y / 2) * w + (x & ~1u);
                const int u = int(uvPlane[chroma]) - 128, v = int(uvPlane[chroma + 1]) - 128;
                dst[4 * x] = clip((298 * lum + 409 * v + 128) >> 8);
                dst[4 * x + 1] = clip((298 * lum - 100 * u - 208 * v + 128) >> 8);
                dst[4 * x + 2] = clip((298 * lum + 516 * u + 128) >> 8);
                dst[4 * x + 3] = 255;
            }
        }
        context->Unmap(texture.Get(), 0);
        return true;
    }
	bool readback() {
		D3D11_TEXTURE2D_DESC desc{};
		texture->GetDesc(&desc);
		desc.Usage = D3D11_USAGE_STAGING;
		desc.BindFlags = 0;
		desc.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
		ComPtr<ID3D11Texture2D> staging;
		if (FAILED(device->CreateTexture2D(&desc, nullptr, &staging))) return false;
		context->CopyResource(staging.Get(), texture.Get());
		D3D11_MAPPED_SUBRESOURCE mapped{};
		if (FAILED(context->Map(staging.Get(), 0, D3D11_MAP_READ, 0, &mapped))) return false;
		uint64_t hash = 14695981039346656037ull;
		for (unsigned y = 0; y < height; ++y) {
			const auto* row = static_cast<const uint8_t*>(mapped.pData) + size_t(y) * mapped.RowPitch;
			for (unsigned x = 0; x < width * 4; ++x) hash = (hash ^ row[x]) * 1099511628211ull;
		}
		context->Unmap(staging.Get(), 0);
		std::fprintf(stderr, "Video %x: DX11 first frame readback %016llx\n", id,
			static_cast<unsigned long long>(hash));
		return true;
	}
};
std::unique_ptr<State> state;
}

bool initialize(ID3D11DeviceContext* context) {
    if (!context) return false;
    state = std::make_unique<State>();
    state->context = context;
    context->GetDevice(&state->device);
    return bool(state->device);
}
void shutdown() {
    if (state && state->id && state->audio && state->audio->enabled())
        std::fprintf(stderr, "Video %x: stopped with audio clock %.3f s, %zu buffers queued\n",
            state->id, state->audio->clockSeconds(), state->audio->pendingBuffers());
    state.reset();
}
const std::string& failureReason() { static const std::string unavailable = "video player is unavailable"; return state ? state->error : unavailable; }
bool active() { return state && state->id && !state->inMovie; }
MovieVideo movieVideo() {
    if (!state || !state->id || !state->inMovie) return {};
    return {state->view.Get(), true, state->clock.seconds()};
}
void stopMovieVideo() { if (state && state->id && state->inMovie) state->stop(); }
bool popEvent(Event& event) {
    if (!state || state->events.empty()) return false;
    event = state->events.front(); state->events.pop_front(); return true;
}
static bool startPath(uint32_t id, const std::string& path) {
    if (!state || !id) return false;
    if (state->id) state->stop();
    state->error.clear();
    state->path = path;
    auto* fs = cdc::archiveFileSystem_default;
    const auto* entry = fs ? fs->lookupEntry(state->path.c_str()) : nullptr;
    if (!entry || entry->compressedSize) {
        state->error = entry ? "compressed USM cannot be streamed" : "USM is missing from the archive";
        std::fprintf(stderr, "Video %x: %s (%s)\n", id, state->error.c_str(), state->path.c_str());
        return false;
    }
    state->source.reset(fs->createFile(state->path.c_str()));
    if (!state->source) { state->error = "USM could not be opened"; return false; }
    state->id = id;
    state->packets = std::make_unique<UsmReader>(entry->uncompressedSize,
        [](uint64_t at, void* dst, size_t count) { return state && state->read(at, dst, count); });
    std::fprintf(stderr, "Video %x: playing %s\n", id, state->path.c_str());
    return true;
}
static bool playRecord(uint32_t id, bool inMovie) {
    if (!state || !id) return false;
    std::string path, error;
    const auto* record = DTPDataSection::getPointer(id) ? cdc::getDtp<dtp::GfxVideo>(id) : nullptr;
    if (!archivePath(record ? record->path : nullptr, path, error)) {
        state->error = error;
        std::fprintf(stderr, "Video %x: %s\n", id, error.c_str()); return false;
    }
    if (!startPath(id, path)) return false;
    state->inMovie = inMovie;
    state->chooseSound(*record);
    return true;
}
bool play(uint32_t id) { return playRecord(id, false); }
bool playInMovie(uint32_t id) { return playRecord(id, true); }
bool playBootLogo() {
    return startPath(bootVideo,
        "pc-w\\design_database\\videos\\cinematics\\game_intro\\amdgamingevolved.usm");
}
void skip() {
    if (active()) state->stop();
}
void update(float delta) {
    if (!state || !state->id) return;
    State& s = *state;
    if (s.audio) s.audio->update();
    if (s.audio) s.audio->setGain(cdc::AudioBusGain(cdc::AudioBus::Dialog));
    s.clock.advance(delta, s.audio && s.audio->pendingBuffers(), s.audio ? s.audio->clockSeconds() : 0);
    const double seconds = s.clock.seconds();
    const int64_t ahead = int64_t((seconds + 0.5) * 10000000);
    for (unsigned i = 0; i < 80 && !s.ended &&
         (!s.decoder || s.decoder->frames().empty() || s.decoder->frames().back().time < ahead); ++i) {
        Packet packet;
        if (!s.packets->next(packet)) {
            if (!s.packets->error().empty()) { s.fail(s.packets->error()); return; }
            s.ended = true;
            s.mixer.end(AudioMixer::Main); s.mixer.end(AudioMixer::Speech); // what is left of them
            if (!s.submitSound()) s.loseSound();
            if (s.decoder && !s.decoder->finish(s.error)) { s.fail(s.error); return; }
            break;
        }
        if (packet.kind == Packet::Audio && s.speechChannel && packet.channel == s.speechChannel && packet.type == 0 && !s.soundFailed) {
            if (!packet.size || packet.size > 1024 * 1024) { s.fail("invalid ADX packet size"); return; }
            std::vector<uint8_t> bytes(packet.size);
            if (!s.read(packet.offset, bytes.data(), bytes.size())) { s.fail("ADX packet read failed"); return; }
            if (!s.speech) {
                s.speech = std::make_unique<AdxDecoder>();
                if (!s.speech->open(bytes.data(), bytes.size(), s.error)) s.loseSpeech(s.error);
                else if (s.adx && s.adx->rate() != s.speech->rate()) s.loseSpeech("its sample rate differs");
                else s.mixer.open(AudioMixer::Speech, s.speech->channels(), s.speechGain);
            } else {
                std::vector<int16_t> pcm;
                if (!s.speech->feed(bytes.data(), bytes.size(), pcm, s.error)) { s.loseSpeech(s.error); continue; }
                s.mixer.add(AudioMixer::Speech, pcm);
                if (s.speech->samples() == s.speech->totalSamples()) s.mixer.end(AudioMixer::Speech);
                if (s.adx && !s.submitSound()) { s.loseSound(); continue; }
            }
        }
        if (packet.kind == Packet::Audio && packet.channel == 0 && packet.type == 0 && !s.soundFailed) {
            if (!packet.size || packet.size > 1024 * 1024) { s.fail("invalid ADX packet size"); return; }
            std::vector<uint8_t> bytes(packet.size);
            if (!s.read(packet.offset, bytes.data(), bytes.size())) { s.fail("ADX packet read failed"); return; }
            if (!s.adx) {
                s.adx = std::make_unique<AdxDecoder>();
                if (!s.adx->open(bytes.data(), bytes.size(), s.error)) { s.loseSound(); continue; }
                if (s.speech && s.speech->rate() != s.adx->rate()) s.loseSpeech("its sample rate differs");
                s.mixer.open(AudioMixer::Main, s.adx->channels(), s.mainGain);
                s.mixer.expectSpeech(s.speechChannel && !s.speech);
                s.audio = std::make_unique<VideoAudio>();
                if (!s.audio->open(s.adx->rate(), 2, s.error)) {
                    s.loseSound();
                } else {
                    std::fprintf(stderr, "Video %x: ADX audio %u Hz, %u channels, %u samples%s\n",
                        s.id, s.adx->rate(), s.adx->channels(), s.adx->totalSamples(),
                        s.audio->enabled() ? "" : " (silent test backend)");
                }
            } else {
                std::vector<int16_t> pcm;
                if (!s.adx->feed(bytes.data(), bytes.size(), pcm, s.error)) { s.loseSound(); continue; }
                s.mixer.add(AudioMixer::Main, pcm);
                if (s.adx->samples() == s.adx->totalSamples()) s.mixer.end(AudioMixer::Main);
                if (!s.submitSound()) { s.loseSound(); continue; }
            }
        }
        if (packet.kind == Packet::Subtitle && packet.type == 0 && !s.subtitleReported) {
            std::fprintf(stderr, "Video %x: embedded subtitles are not shown yet\n", s.id); s.subtitleReported = true;
        }
        if (packet.kind != Packet::Video || packet.type != 0 || !packet.size) continue;
        if (packet.size > 16 * 1024 * 1024 || !packet.rate) { s.fail("invalid video packet size or time base"); return; }
        std::vector<uint8_t> data(packet.size);
        if (!s.read(packet.offset, data.data(), data.size())) { s.fail("video packet read failed"); return; }
        if (!s.decoder) {
            if (data.size() < 8 || std::memcmp(data.data(), "\0\0\1\xb3", 4)) { s.fail("MPEG-2 sequence header is missing"); return; }
            s.width = uint32_t(data[4]) << 4 | data[5] >> 4;
            s.height = uint32_t(data[5] & 15) << 8 | data[6];
            s.decoder = std::make_unique<Mpeg2Decoder>();
            if (!s.decoder->open(s.width, s.height, s.error)) { s.fail(s.error); return; }
            if (s.tellsGraphs()) s.events.push_back({s.id, 0}); // VideoStarted
            s.started = true;
        }
        if (!s.decoder->feed(data.data(), data.size(), int64_t(packet.time) * 10000000 / packet.rate, s.error)) {
            s.fail(s.error); return;
        }
    }
    if (!s.decoder) return;
    auto& frames = s.decoder->frames();
    const int64_t now = int64_t(seconds * 10000000);
    while (frames.size() > 1 && frames[1].time <= now) frames.pop_front(); // late, only the last one shows
    if (!frames.empty() && frames.front().time <= now) {
        VideoFrame frame = std::move(frames.front()); frames.pop_front();
        s.lastFrame = double(frame.time) / 10000000;
        if (!s.showFrame(frame)) { s.fail("video frame upload failed"); return; }
        if (!s.readbackDone && std::getenv("ICARUS_VIDEO_SMOKE")) {
            if (!s.readback()) { s.fail("video DX11 readback failed"); return; }
            s.readbackDone = true;
        }
        if (!s.firstShown) {
            std::fprintf(stderr, "Video %x: first frame shown at %.3f s (%ux%u)\n",
                s.id, seconds, frame.width, frame.height);
            s.firstShown = true;
        }
    }
    if (s.ended && frames.empty() && seconds > s.lastFrame + 1.0 / 30.0) {
        std::fprintf(stderr, "Video %x: completed at %.3f s\n", s.id, seconds);
        if (s.tellsGraphs()) s.events.push_back({s.id, 1}); // VideoEnded
        s.releaseVideo();
    }
}
void draw() {
    if (!active() || !state->view) return;
    auto* viewport = ImGui::GetMainViewport();
    auto* list = ImGui::GetForegroundDrawList();
    const ImVec2 min = viewport->Pos, max{min.x + viewport->Size.x, min.y + viewport->Size.y};
    list->AddRectFilled(min, max, IM_COL32_BLACK);
    const float scale = std::min(viewport->Size.x / state->width, viewport->Size.y / state->height);
    const ImVec2 at{min.x + (viewport->Size.x - state->width * scale) / 2,
                    min.y + (viewport->Size.y - state->height * scale) / 2};
    list->AddImage(FrameImages<ID3D11ShaderResourceView>::Get().Keep(state->view.Get()), at, {at.x + state->width * scale, at.y + state->height * scale});
}
}
#else
namespace icarus::video {
bool initialize(ID3D11DeviceContext*) { return false; }
void shutdown() {}
bool play(uint32_t) { return false; }
bool playInMovie(uint32_t) { return false; }
MovieVideo movieVideo() { return {}; }
void stopMovieVideo() {}
bool playBootLogo() { return false; }
void update(float) {}
void draw() {}
void skip() {}
bool active() { return false; }
bool popEvent(Event&) { return false; }
const std::string& failureReason() { static const std::string error = "video playback is unavailable on this build"; return error; }
}
#endif
