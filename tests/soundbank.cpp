// Reads and decodes sound banks, including damaged ones.
#include "banks.h"
#include "cdcSound/SoundBank.h"
#include <cstdio>
#include <cstdlib>
#include <string>

using namespace cdc;
#define CHECK(x) do { if (!(x)) { std::fprintf(stderr, "line %d: %s\n", __LINE__, #x); std::abort(); } } while (0)

// Ends exactly at the end of an allocation, so that AddressSanitizer sees reads beyond it
static const char* read(const std::vector<char>& bytes, SoundBank& sound) { return ReadSoundBank(bytes.data(), uint32_t(bytes.size()), sound); }

static void decode(const SoundBank& sound) {
    if (sound.codec == SoundBank::kMpeg) CHECK(UnpadMpeg(sound).size() <= sound.size);
    else CHECK(DecodeSoundBank(sound).size() == size_t(sound.frames) * sound.channels);
}

int main() {
    SoundBank s;
    const std::vector<int16_t> pcm{1, -2, 300, -32768, 32767, 5};
    Bank b{pcmBytes(pcm), 6, PCM16, 22050};
    CHECK(!read(b.bytes(), s) && s.codec == SoundBank::kPcm16 && s.channels == 1 && s.sampleRate == 22050);
    CHECK(s.frames == 6 && s.size == 12 && s.loop == SoundBank::kNone && s.loopStart == 0 && s.loopEnd == 6);
    { auto bytes = b.bytes(); CHECK(!read(bytes, s) && DecodeSoundBank(s) == pcm); }
    // More sounds and longer headers in front of the data, and data of other sounds behind it
    {
        auto bytes = b.bytes();
        bytes.insert(bytes.begin() + 0x80, 0x68, 'x');
        bytes[4] = 2; bytes[8] = char(0xB8); bytes[0x30] = 0x58;
        bytes.resize(bytes.size() + 99);
        CHECK(!read(bytes, s) && DecodeSoundBank(s) == pcm);
    }
    b.channels = 2; b.mode |= 2; b.loopStart = 1; b.loopLast = 1; b.frames = 3;
    CHECK(!read(b.bytes(), s) && s.loop == SoundBank::kForward && s.loopStart == 0 && s.loopEnd == 3); // one frame is no range
    b.loopLast = 2; b.mode ^= 6;
    { auto bytes = b.bytes(); CHECK(!read(bytes, s) && s.loop == SoundBank::kPingPong && s.loopStart == 1 && s.loopEnd == 3 && DecodeSoundBank(s) == pcm); }
    b.frames = 99; b.loopLast = 98;
    CHECK(!read(b.bytes(), s) && s.frames == 3 && s.loopEnd == 3); // no more than there is
    Bank big{{1, 2, char(0x80), 0}, 2, PCM16, 8000, 1, 8};
    { auto bytes = big.bytes(); CHECK(!read(bytes, s) && (DecodeSoundBank(s) == std::vector<int16_t>{0x102, -32768})); }
    Bank eight{{0, char(128), char(255)}, 3, PCM8 | SIGNED, 8000};
    { auto bytes = eight.bytes(); CHECK(!read(bytes, s) && (DecodeSoundBank(s) == std::vector<int16_t>{-32768, 0, 32512})); }

    // One IMA block by hand: 1000, then steps of 7: +11 with code 7, which goes to step 8 later in the table
    {
        std::vector<char> block(36);
        block[0] = char(1000 & 255); block[1] = 1000 >> 8;
        block[4] = char(0xF7); // low nibble first
        Bank ima{block, 64, IMA, 8000};
        auto bytes = ima.bytes();
        CHECK(!read(bytes, s) && s.codec == SoundBank::kImaAdpcm && s.frames == 64);
        const auto out = DecodeSoundBank(s);
        // 0+1+3+7 up, then step 16: 2+4+8+16 down, then code 0 adds an eighth of steps 34, 31, 28 ...
        CHECK(out.size() == 64 && out[0] == 1000 && out[1] == 1011 && out[2] == 981 && out[3] == 985 && out[4] == 988 && out[5] == 991);
        ima.frames = 40;
        bytes = ima.bytes();
        CHECK(!read(bytes, s) && DecodeSoundBank(s) == std::vector<int16_t>(out.begin(), out.begin() + 40));
        bytes[0x80 + 2] = char(200); // step index out of the table
        CHECK(!read(bytes, s) && DecodeSoundBank(s).size() == 40);
        auto stereo = imaBytes(128, 2);
        auto left = stereo, right = stereo;
        left.clear(); right.clear();
        for (size_t i = 0; i < stereo.size(); ++i) (i / 4 % 2 ? right : left).push_back(stereo[i]);
        std::vector<int16_t> parts[2];
        for (int c = 0; c < 2; ++c) {
            bytes = Bank{c ? right : left, 64, IMA, 8000}.bytes();
            CHECK(!read(bytes, s));
            parts[c] = DecodeSoundBank(s);
        }
        bytes = Bank{stereo, 64, IMA, 8000, 2}.bytes();
        CHECK(!read(bytes, s));
        const auto both = DecodeSoundBank(s);
        for (int i = 0; i < 128; ++i) CHECK(both[i] == parts[i % 2][i / 2]);
    }
    // MPEG frames come out the same however they were padded
    for (uint32_t rate : {44100u, 48000u}) {
        const auto plain = mp3Bytes(20, rate, 2, 1);
        for (uint32_t flags : {0u, 0x20u, 0x40u}) {
            Bank mpeg{mp3Bytes(20, rate, 2, flags == 0x40 ? 4 : flags ? 2 : 1), 20 * 1152, MPEG, rate, 2, flags};
            auto bytes = mpeg.bytes();
            CHECK(!read(bytes, s) && s.codec == SoundBank::kMpeg && s.frames == 20 * 1152);
            const auto frames = UnpadMpeg(s);
            CHECK(frames.size() == plain.size() && !std::memcmp(frames.data(), plain.data(), plain.size()));
        }
    }

    // Damaged banks
    const auto good = Bank{pcmBytes(pcm), 6, PCM16, 22050}.bytes();
    int rejected = 0;
    auto bad = [&](size_t at, uint32_t value, int size) {
        auto bytes = good;
        std::memcpy(&bytes[at], &value, size);
        if (!read(bytes, s)) { std::fprintf(stderr, "accepted %x at %zx\n", value, at); std::abort(); }
        ++rejected;
    };
    bad(0, 0x35425346, 4);
    bad(4, 0, 4); // no sounds
    bad(8, 0, 4); bad(8, 0x4F, 4); bad(8, 0xFFFFFFFF, 4); bad(8, 0x5D, 4); // headers
    bad(0x14, 4, 4); // encrypted
    bad(0x30, 0, 2); bad(0x30, 0x4F, 2); bad(0x30, 0x51, 2);
    bad(0x50, 0, 4); // no frames
    bad(0x54, 0, 4); bad(0x54, 1, 4); bad(0x54, 13, 4); bad(0x54, 0xFFFFFFFF, 4); // data
    bad(0x64, 0, 4); bad(0x64, 0xFFFFFFFF, 4); // rate
    bad(0x6E, 0, 2); bad(0x6E, 3, 2); // channels
    for (uint32_t codec : {0x200000u, 0x800000u, 0x1000000u, 0x2000000u, 0x8000000u}) bad(0x60, codec, 4);
    CHECK(ReadSoundBank(nullptr, 0, s) && ReadSoundBank(nullptr, 100, s));
    for (const auto& whole : {good, Bank{imaBytes(256, 2), 128, IMA, 8000, 2}.bytes(), Bank{mp3Bytes(2, 44100, 1, 4), 2304, MPEG, 44100, 1, 0x40}.bytes()}) {
        for (size_t size = 0; size < whole.size(); ++size)
            CHECK(read(std::vector<char>(whole.begin(), whole.begin() + size), s));
        // Any damage is either reported or harmless
        uint32_t seed = 3;
        for (int i = 0; i < 20000; ++i) {
            auto bytes = whole;
            for (int k = 0; k < 3; ++k) {
                seed = seed * 1664525 + 1013904223;
                bytes[(seed >> 8) % bytes.size()] = char(seed >> 24);
            }
            if (!read(bytes, s)) decode(s);
        }
    }
    std::printf("sound banks passed, %d damaged headers\n", rejected);
}
