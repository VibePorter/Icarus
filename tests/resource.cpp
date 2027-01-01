#include "cdcResource/DRMReader.h"
#include <cstdio>
extern "C" {
#include "miniz/miniz.h" // to compress
}

using namespace cdc::drm;
using Bytes = std::vector<char>;
#define CHECK(x) do { if (!(x)) { std::fprintf(stderr, "line %d: %s\n", __LINE__, #x); return 1; } } while (0)

// Encode fixture fields independently of the reader.
static void put(Bytes& b, size_t i, uint32_t v) {
    b[i] = char(v); b[i+1] = char(v >> 8); b[i+2] = char(v >> 16); b[i+3] = char(v >> 24);
}

int main() {
    // Headers end at 72, dependency bytes end at 76, fixups occupy 80..123.
    // First payload at 128, second at 160. No final padding required.
    Bytes blob(164);
    put(blob, 4, 3); put(blob, 8, 1);
    put(blob, 24, 2); put(blob, 28, 1);
    put(blob, 32, 20); put(blob, 36, 0x12340007);
    put(blob, 40, (44 << 8) | 11); put(blob, 44, 99);
    put(blob, 52, 4); put(blob, 56, 8);
    blob[73] = 'a'; blob[74] = 'b';
    for (auto off : {80,84,88,96}) put(blob, off, 1);
    put(blob, 100, 1); put(blob, 104, 19);
    put(blob, 108, (2 << 14) | 1); put(blob, 112, 3 << 6);
    put(blob, 116, (7 << 25) | 3); put(blob, 120, (8 << 25) | 4);

    Plan plan{};
    CHECK(unpack(blob));
    Bytes shifted(1, 'x');
    shifted.insert(shifted.end(), blob.begin(), blob.end());
    CHECK(decode(shifted.data()+1, blob.size(), plan));
    CHECK(plan.root == 1 && plan.dependencies == 73 && plan.dependencyBytes == 3);
    CHECK(plan.sections.size() == 2 && plan.sections[0].version == 0x1234);
    CHECK(plan.sections[0].payload == 128 && plan.sections[1].payload == 160);
    CHECK(plan.fixups.size() == 4);
    const auto& f = plan.fixups;
    CHECK(f[0].kind == 0 && f[0].site == 1 && f[0].offset == 19);
    CHECK(f[1].kind == 1 && f[1].site == 8 && f[1].target == 1 && f[1].offset == 3);
    CHECK(f[2].kind == 2 && f[2].site == 12 && f[2].target == 7);
    CHECK(f[3].kind == 4 && f[3].site == 16 && f[3].target == 8);
    for (auto fixup : f) {
        Bytes payload(22, '!');
        auto* slot = payload.data()+1+fixup.site;
        storeSlot(slot, 0x89abcdef);
        CHECK(slot[-1] == '!' && slot[4] == '!' && word(slot) == 0x89abcdef);
    }
    // Simulate native address storage without constructing invalid pointers.
    const uintptr_t high = sizeof(uintptr_t) == 8 ? uintptr_t(0x100000000ULL) : 0;
    auto base = [high](uint32_t index) { return high + 0x1000 * (index + 1); };
    auto lookup = [high](uint32_t type, uint32_t id, bool pointer, uintptr_t& value) {
        if (type != (pointer ? 8u : 7u) || id != 42) return false;
        value = pointer ? high + 0x3456 : 17;
        return true;
    };
    uintptr_t resolved[4]{};
    char slot[4];
    storeSlot(slot, 42);
    for (size_t i = 0; i < 4; ++i)
        CHECK(resolve(f[i], slot, base, lookup, resolved[i]));
    CHECK(resolved[0] == high + 0x1013 && resolved[1] == high + 0x2003);
    CHECK(resolved[2] == 17 && resolved[3] == high + 0x3456 && word(slot) == 42);
    CHECK(!resolve(f[1], slot, [](uint32_t) { return uintptr_t(0); }, lookup, resolved[1]));
    CHECK(!resolve(f[1], slot, [](uint32_t) { return UINTPTR_MAX; }, lookup, resolved[1]));
    CHECK(resolved[1] == high + 0x2003);
    for (size_t n = 0; n < blob.size(); ++n)
        CHECK(!decode(blob.data(), n, plan));
    auto rejects = [&](size_t at, uint32_t v) {
        auto bad = blob;
        put(bad, at, v);
        return !decode(bad.data(), bad.size(), plan);
    };
    CHECK(rejects(24, UINT32_MAX) && rejects(28, 2) && rejects(8, UINT32_MAX));
    CHECK(rejects(75, 1) && rejects(36, 16) && rejects(40, 19 << 8));
    CHECK(rejects(80, UINT32_MAX) && rejects(92, 1) && rejects(100, 17));
    CHECK(rejects(104, 21) && rejects(108, 2) && rejects(112, 5 << 6));
    CHECK(rejects(116, 16 << 25) && rejects(120, 5));
    CHECK(plan.fixups.size() == 4 && plan.sections[1].payload == 160);

    auto endTargets = blob;
    put(endTargets, 104, 20);
    put(endTargets, 112, 4 << 6);
    CHECK(decode(endTargets.data(), endTargets.size(), plan));
    CHECK(resolve(plan.fixups[0], slot, base, lookup, resolved[0]));
    CHECK(resolve(plan.fixups[1], slot, base, lookup, resolved[1]));
    CHECK(resolved[0] == base(0) + 20 && resolved[1] == base(1) + 4);

    // One raw 16-byte chunk and one deflated chunk.
    mz_ulong packed = mz_compressBound(148);
    Bytes wrapped(48 + packed);
    put(wrapped, 0, 0x4d524443); put(wrapped, 8, 2);
    put(wrapped, 16, (16 << 8) | 1); put(wrapped, 20, 16);
    put(wrapped, 24, (148 << 8) | 2);
    std::memcpy(wrapped.data()+32, blob.data(), 16);
    CHECK(mz_compress(reinterpret_cast<unsigned char*>(wrapped.data()+48), &packed,
                      reinterpret_cast<const unsigned char*>(blob.data()+16), 148) == MZ_OK);
    put(wrapped, 28, uint32_t(packed));
    wrapped.resize(48 + packed);
    for (size_t n = 0; n < wrapped.size(); ++n) {
        Bytes bad(wrapped.begin(), wrapped.begin()+n);
        CHECK(!unpack(bad));
    }
    for (auto off : {8,16,20,24,28,48}) {
        auto bad = wrapped;
        put(bad, off, off == 24 ? (149 << 8) | 2 : UINT32_MAX);
        const auto before = bad;
        CHECK(!unpack(bad) && bad == before);
    }
    CHECK(unpack(wrapped) && wrapped.size() == 176);
    CHECK(!std::memcmp(wrapped.data(), blob.data(), blob.size()));
    CHECK(decode(wrapped.data(), wrapped.size(), plan));
    std::printf("%zu-bit resource checks passed\n", sizeof(void*) * 8);
}
