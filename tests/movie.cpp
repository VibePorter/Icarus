#include "game/ui/Movie/MovieFile.h"
#include "game/ui/Movie/Requirements.h"
#include <algorithm>
#include <cstdlib>
#include <iostream>
extern "C" {
#include "miniz/miniz.h"
}
using namespace icarus::movie;
static void check(bool condition) { if (!condition) { std::cerr << "movie check failed\n"; std::exit(1); } }
static void word(std::vector<uint8_t>& b, size_t pos, uint32_t v) {
    for (unsigned i = 0; i < 4; ++i) b[pos + i] = uint8_t(v >> (8 * i));
}
static std::vector<uint8_t> fixture() {
    // Original zero-sized stage: RECT has one bit per signed coordinate.
    std::vector<uint8_t> b{'F','W','S',8,0,0,0,0, 0x08,0, 0,30, 1,0, 0x40,0, 0,0};
    word(b, 4, uint32_t(b.size()));
    return b;
}
int main() {
    MovieFile file;
    std::string error;
    auto b = fixture();
    check(read(b.data(), b.size(), file, error));
    check(file.frameRate == 30 * 256 && file.frameCount == 1 && file.tags.size() == 2);
    for (size_t i = 0; i < b.size(); ++i) check(!read(b.data(), i, file, error));
    check(!read(nullptr, b.size(), file, error));
    const auto oldBytes = file.bytes;
    auto bad = b; bad[14] = 0xff; bad[15] = 0xff;
    check(!read(bad.data(), bad.size(), file, error) && file.bytes == oldBytes);
    check(!read(b.data(), b.size(), file, error, {16, 100, 4}));
    check(!read(b.data(), b.size(), file, error, {1024, 1, 4}));
    // Compressed movie and exact game container, including corrupt zlib checks.
    mz_ulong packedSize = mz_compressBound(static_cast<mz_ulong>(b.size() - 8));
    std::vector<uint8_t> compressed(8 + packedSize);
    std::copy(b.begin(), b.begin() + 8, compressed.begin()); compressed[0] = 'C'; compressed[1] = 'F'; compressed[2] = 'X';
    check(mz_compress(compressed.data() + 8, &packedSize, b.data() + 8, static_cast<mz_ulong>(b.size() - 8)) == MZ_OK);
    compressed.resize(8 + packedSize);
    check(read(compressed.data(), compressed.size(), file, error) && file.gfx);
    std::vector<uint8_t> container(4); word(container, 0, uint32_t(compressed.size()));
    container.insert(container.end(), compressed.begin(), compressed.end());
    check(read(container.data(), container.size(), file, error));
    container.insert(container.end(), {0x12, 0x34, 0x56});
    check(read(container.data(), container.size(), file, error) && file.containerTail.size() == 3);
    container[0] = 0xff; check(!read(container.data(), container.size(), file, error));
    compressed.back() ^= 0x80; check(!read(compressed.data(), compressed.size(), file, error));
    // Sprite with its own End, plus a long tag containing arbitrary bytes.
    b = fixture(); b.resize(14);
    b.insert(b.end(), {0xc6,9, 1,0,1,0,0,0, 0x7f,0xfa, 3,0,0,0,1,2,3, 0,0});
    word(b, 4, uint32_t(b.size()));
    check(read(b.data(), b.size(), file, error));
    check(file.tags.size() == 4 && file.tags[1].depth == 1 && file.tags[2].code == 1001);
    check(!read(b.data(), b.size(), file, error, {1024, 100, 0}));
    // Missing nested End and oversized child length must not consume the parent.
    bad = b; bad[20] = 0x40;
    check(!read(bad.data(), bad.size(), file, error));
    bad = b; bad[14] = 0xff;
    check(!read(bad.data(), bad.size(), file, error));
    // Original metadata records; no retail strings or assets.
    auto oneTag = [](uint16_t code, std::vector<uint8_t> bytes) {
        MovieFile m; m.bytes = std::move(bytes); m.tags.push_back({code, 0, m.bytes.size(), 0}); return m;
    };
    Requirements requirements;
    auto image = oneTag(1009, {1,0,0,0, 2,0, 64,0, 32,0, 1,'a', 5,'a','.','t','g','a'});
    check(analyze(image, requirements, error));
    check(requirements.images.size() == 1 && requirements.images[0].file == "a.tga" && requirements.images[0].width == 64);
    for (size_t i = 0; i < image.bytes.size(); ++i) {
        auto truncated = image; truncated.bytes.resize(i); truncated.tags[0].size = i;
        check(!analyze(truncated, requirements, error));
    }
    auto imported = oneTag(71, {'f',0,1,0, 1,0, 7,0,'F',0});
    check(analyze(imported, requirements, error) && requirements.imports[0].library == "f" && requirements.imports[0].id == 7);
    auto font = oneTag(75, {2,0, 0,0, 1,'F', 3,0});
    check(analyze(font, requirements, error) && requirements.fonts[0].glyphs == 3);
    // Constant pool, nested Function2 with Push string and Return, then End.
    auto actions = oneTag(12, {0x88,4,0,1,0,'x',0, 0x8e,9,0,'f',0,0,0,0,0,0,8,0,
                               0x96,3,0,0,'v',0,0x3e,0, 0});
    check(analyze(actions, requirements, error));
    check(requirements.instructions == 4 && requirements.opcodes[0x96] == 1 && requirements.scriptNames.count("v"));
    const auto previous = requirements.instructions;
    auto invalidActions = actions; invalidActions.bytes[17] = 0xff;
    check(!analyze(invalidActions, requirements, error) && requirements.instructions == previous);
    check(!analyze(actions, requirements, error, {2,100,1024,64}));
    check(!analyze(actions, requirements, error, {100,100,1024,0}));
    auto invalidPush = oneTag(12, {0x96,1,0,0xff,0});
    check(!analyze(invalidPush, requirements, error));
    auto invalidPool = oneTag(12, {0x88,4,0,1,0,'x','y',0});
    check(!analyze(invalidPool, requirements, error));
    auto with = oneTag(12, {0x94,2,0,1,0,0x06,0});
    check(analyze(with, requirements, error) && requirements.opcodes[6] == 1);
    auto tryBlock = oneTag(12, {0x8f,8,0,4,1,0,0,0,0,0,1,0x06,0});
    check(analyze(tryBlock, requirements, error) && requirements.opcodes[6] == 1);
    image.tags[0].offset = SIZE_MAX;
    check(!analyze(image, requirements, error));
    std::cout << "movie parser and requirements checks passed\n";
}
