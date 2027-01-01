#include "game/video/Usm.h"
#include "game/video/AdxDecoder.h"
#include "game/video/AudioMixer.h"
#include "game/video/VideoClock.h"
#include <algorithm>
#include <array>
#include <cstdint>
#include <cstring>
#include <stdexcept>
#include <string>
#include <vector>

using namespace icarus::video;
#define CHECK(condition) do { if (!(condition)) throw std::runtime_error(#condition); } while (false)

static void be32(std::vector<uint8_t>& bytes, size_t at, uint32_t value) {
    for (unsigned i = 0; i < 4; ++i) bytes[at + i] = uint8_t(value >> (24 - 8 * i));
}
static void chunk(std::vector<uint8_t>& stream, const char* name, uint32_t type,
                  uint8_t channel, uint8_t padding, size_t body, uint32_t timestamp) {
    const size_t at = stream.size(); stream.resize(at + 32 + body);
    std::memcpy(stream.data() + at, name, 4);
    be32(stream, at + 4, uint32_t(body + 24));
    stream[at + 8] = 0; stream[at + 9] = 24; stream[at + 11] = padding;
    be32(stream, at + 12, uint32_t(channel) << 24 | type);
    be32(stream, at + 16, timestamp); be32(stream, at + 20, 3000);
}

static void mixing() {
    using Pcm = std::vector<int16_t>;
    AudioMixer alone(10); // mono, half as loud
    alone.open(AudioMixer::Main, 1, 0.5f);
    alone.add(AudioMixer::Main, {100, -200});
    alone.add(AudioMixer::Speech, {7}); // not open
    CHECK(alone.take() == Pcm({50, 50, -100, -100}) && alone.take().empty());

    AudioMixer both(10);
    both.open(AudioMixer::Main, 2, 1);
    both.expectSpeech(true);
    both.add(AudioMixer::Main, {1, 2, 3, 4, 30000, 6});
    CHECK(both.take().empty()); // the speech may still come
    both.open(AudioMixer::Speech, 1, 1);
    both.add(AudioMixer::Speech, {10, 20});
    CHECK(both.take() == Pcm({11, 12, 23, 24}));
    both.add(AudioMixer::Speech, {30000, 5});
    CHECK(both.take() == Pcm({32767, 30006})); // at most as loud as possible
    both.end(AudioMixer::Main);
    both.add(AudioMixer::Main, {9, 9});
    CHECK(both.take() == Pcm({5, 5}));
    both.add(AudioMixer::Speech, {6});
    both.end(AudioMixer::Speech);
    CHECK(both.take() == Pcm({6, 6}) && both.take().empty());

    AudioMixer silent(10); // there is no speech, which shows after two seconds
    silent.open(AudioMixer::Main, 1, 1);
    silent.expectSpeech(true);
    silent.add(AudioMixer::Main, Pcm(19, 1));
    CHECK(silent.take().empty());
    silent.add(AudioMixer::Main, {1});
    CHECK(silent.take().size() == 40);

    AudioMixer stopped(10); // or it stops
    stopped.open(AudioMixer::Main, 1, 1);
    stopped.open(AudioMixer::Speech, 1, 1);
    stopped.add(AudioMixer::Main, Pcm(20, 1));
    CHECK(stopped.take().empty());
    stopped.add(AudioMixer::Main, {1});
    CHECK(stopped.take().size() == 42);
}

int main() {
    mixing();
    std::string path, error;
    CHECK(archivePath("cinematics\\final_cinematics\\cut_01_shq0_1a_planspreparation\\source.avi", path, error));
    CHECK(path == "pc-w\\design_database\\videos\\cinematics\\final_cinematics\\cut_01_shq0_1a_planspreparation\\source.usm");
    CHECK(archivePath("tutorials/moving.AVI", path, error) && path == "pc-w\\design_database\\videos\\tutorials\\moving.usm");
    CHECK(!archivePath(nullptr, path, error) && !archivePath("", path, error));
    CHECK(!archivePath(std::string(256, 'x').c_str(), path, error) && !archivePath("line\nbreak.avi", path, error));
    CHECK(!archivePath("..\\bad.avi", path, error) && !archivePath("c:\\bad.avi", path, error) && !archivePath("sound.wav", path, error));

    std::vector<uint8_t> data;
    chunk(data, "CRID", 1, 0, 0, 8, 0);
    chunk(data, "@SFV", 0, 0, 4, 80, 100);
    chunk(data, "@SFA", 0, 2, 2, 12, 100);
    chunk(data, "@SBT", 1, 0, 0, 8, 100);
    auto read = [&](uint64_t at, void* dst, size_t size) {
        if (at > data.size() || size > data.size() - size_t(at)) return false;
        std::memcpy(dst, data.data() + at, size); return true;
    };
    UsmReader parser(data.size(), read);
    Packet p;
    CHECK(parser.next(p) && p.kind == Packet::Other && p.type == 1);
    CHECK(parser.next(p) && p.kind == Packet::Video && p.offset == 40 + 32 + 64 && p.size == 12 && p.time == 100);
    CHECK(parser.next(p) && p.kind == Packet::Audio && p.channel == 2 && p.size == 10);
    CHECK(parser.next(p) && p.kind == Packet::Subtitle && p.type == 1);
    CHECK(!parser.next(p) && parser.finished());

    data[44] = 0xff; // second chunk's big-endian size is now outside the stream
    UsmReader broken(data.size(), read);
    CHECK(broken.next(p) && !broken.next(p) && !broken.error().empty());
    data[44] = 0;
    UsmReader failed(data.size(), [](uint64_t, void*, size_t) { return false; });
    CHECK(!failed.next(p) && !failed.error().empty());

    std::array<uint8_t, 64> header{};
    header[0] = 0x80; header[2] = 0; header[3] = 60;
    header[4] = 3; header[5] = 18; header[6] = 4; header[7] = 2;
    header[8] = 0; header[9] = 0; header[10] = 0xac; header[11] = 0x44;
    header[15] = 64; header[16] = 1; header[17] = 0xf4;
    std::memcpy(header.data() + 58, "(c)CRI", 6);
    AdxDecoder adx;
    CHECK(adx.open(header.data(), header.size(), error));
    CHECK(adx.rate() == 44100 && adx.channels() == 2 && adx.totalSamples() == 64);
    std::array<uint8_t, 72> coded{};
    coded[2] = coded[20] = 0x10;
    std::vector<int16_t> pcm;
    CHECK(adx.feed(coded.data(), coded.size(), pcm, error));
    CHECK(pcm.size() == 128 && pcm[0] == 1 && pcm[1] == 1 && adx.samples() == 64);
    CHECK(!adx.feed(coded.data(), coded.size(), pcm, error));
    CHECK(!adx.feed(coded.data(), 35, pcm, error));
    header[7] = 1; // mono, like the longest retail video
    CHECK(adx.open(header.data(), header.size(), error) && adx.channels() == 1);
    CHECK(adx.feed(coded.data(), 36, pcm, error));
    CHECK(pcm.size() == 64 && pcm[0] == 1 && adx.samples() == 64);
    header[7] = 3;
    CHECK(!adx.open(header.data(), header.size(), error));
    header[7] = 2;

    data.clear();
    chunk(data, "@CUE", 1, 0, 0, 8, 0);
    chunk(data, "@SFV", 0, 0, 4, 80, 100);
    chunk(data, "JUNK", 0, 0, 0, 8, 0);
    UsmReader cues(data.size(), read);
    CHECK(cues.next(p) && p.kind == Packet::Other);
    CHECK(cues.next(p) && p.kind == Packet::Video);
    CHECK(!cues.next(p) && !cues.error().empty());

    VideoClock clock;
    clock.advance(0.1, true, 1.0);
    CHECK(clock.seconds() == 1.0); // the sound decides
    clock.advance(0.1, true, 0.9);
    CHECK(clock.seconds() == 1.0); // and never turns it back
    clock.advance(0.25, false, 1.0);
    CHECK(clock.seconds() == 1.25); // the sound is over, the picture is not
    clock.advance(9, false, 1.0);
    CHECK(clock.seconds() == 1.5);

    header[19] = 8; // encrypted ADX is deliberately unsupported
    CHECK(!adx.open(header.data(), header.size(), error));
}
