#pragma once
#include "builder.h"
#include <cstring>

namespace meshfile {
// Header, then ModelData at `at`. All offsets below are relative to that.
constexpr uint32_t at = 0x20, GROUPS = 0x80, BATCH = 0x100, DECL = 0x160, VERTS = 0x178,
                   INDICES = 0x19C, GATHER = 0x1A4, BONETABLE = 0x1AC, EXTRA = 0x1B4, BYTES = 0x1B8;
constexpr uint32_t TABLES = 60, THING = 61, MATERIALS = 16;

inline std::vector<Part> fixture() {
    Part r{12, 0, std::vector<char>(at + BYTES)}, t{0, TABLES, std::vector<char>(32)}, x{0, THING, std::vector<char>(16)};
    r.resourceType = 26;
    for (uint32_t i = 0; i < BYTES; ++i) r.bytes[at + i] = char(i);
    auto put = [&](uint32_t offset, uint32_t v) { r.put(at + offset, v); };
    r.local(0, at);
    r.cross(4, 1, 0);
    r.cross(8, 1, MATERIALS);
    put(0x00, 0x6873654D);
    put(0x04, 1); // hasBones
    put(0x0C, 4);
    put(0x54, GROUPS);
    put(0x58, BATCH);
    put(0x5C, BONETABLE);
    put(0x60, INDICES);
    put(0x64, 2 | 1 << 16);
    put(0x70, EXTRA);
    for (uint32_t i = 0; i < 2; ++i) {
        const uint32_t g = GROUPS + i * 0x40;
        put(g + 0x28, i);
        put(g + 0x2C, i);
        put(g + 0x30, UINT32_MAX);
        put(g + 0x34, 1);
        put(g + 0x38, UINT32_MAX);
    }
    put(BATCH + 0x34, 2); // two matrices
    put(BATCH + 0x38, GATHER);
    put(BATCH + 0x3C, VERTS);
    put(BATCH + 0x40, 0); // buffer slot
    put(BATCH + 0x4C, DECL);
    put(BATCH + 0x50, 3);
    put(DECL + 8, 1 | 12 << 16); // one attribute, 12 byte vertices
    // ptr4 table: one word, two entries. Material table: count, two entries.
    t.put(0, 2);
    t.cross(4, 2, 4);
    t.cross(8, 2, 8);
    t.put(MATERIALS, 2);
    t.cross(MATERIALS + 4, 2, 0);
    t.byId(MATERIALS + 8, 0, 999); // absent material
    return {r, t, x};
}
}

namespace terrainfile {
// RenderTerrainData, then the header at `at`. All offsets below are relative to that.
constexpr uint32_t at = 0x20, NODES = 0x44, GROUPS = 0x84, DECLS = 0xE4, DECL1 = 0xFC, BUFFERS = 0x11C,
                   GEOM = 0x13C, CHUNKS = 0x144, VERTS0 = 0x168, VERTS1 = 0x18C, INDICES = 0x1AC, BYTES = 0x1B8;
constexpr uint32_t TABLES = 60, THING = 61, MATERIALS = 16;

inline std::vector<Part> fixture() {
    Part r{12, 0, std::vector<char>(at + BYTES)}, t{0, TABLES, std::vector<char>(28)}, x{0, THING, std::vector<char>(16)};
    r.resourceType = 24;
    for (uint32_t i = 0; i < BYTES; ++i) r.bytes[at + i] = char(i);
    auto put = [&](uint32_t offset, std::vector<uint32_t> words) {
        for (uint32_t v : words) { r.put(at + offset, v); offset += 4; }
    };
    r.local(4, at);
    r.cross(8, 1, 0);
    r.cross(12, 1, MATERIALS);
    put(0, {0x33221100, NODES, 2, GROUPS, 3, DECLS, 2, 56, BUFFERS, 2, GEOM, 0, 2, INDICES, 6, BYTES, 0x43424140});
    // material, buffer, flags, passes (replaced), four textures
    put(GROUPS, {1, 1, 0xAAAA0000, 0xDEAD, 0, UINT32_MAX, 1, UINT32_MAX});
    put(GROUPS + 0x20, {0, 0, 2, 0xDEAD, UINT32_MAX, UINT32_MAX, UINT32_MAX, UINT32_MAX});
    put(GROUPS + 0x40, {0, 0, 6, 0xDEAD, UINT32_MAX, UINT32_MAX, UINT32_MAX, 0});
    put(DECLS + 8, {1 | 12 << 16}); // one attribute, then two
    put(DECL1 + 8, {2 | 16 << 16});
    put(BUFFERS, {VERTS0, 0x51515151, 3, 0});
    put(BUFFERS + 16, {VERTS1, 0x61616161, 2, 1});
    put(GEOM, {0, CHUNKS}); // node 0 has no geometry
    put(CHUNKS, {0xBBBB0002, 2 | 3 << 16, 0, 0x00020000, 0xCCCC0007, 0 | 3 << 16, 3, 0x00010000, 0});
    t.put(0, 2); // textures, then materials
    t.cross(4, 2, 0);
    t.byId(8, 0, 999); // absent texture
    t.put(MATERIALS, 2);
    t.byId(MATERIALS + 4, 0, 999); // absent material
    t.cross(MATERIALS + 8, 2, 4);
    return {r, t, x};
}
}

namespace materialfile {
// Material with two passes. Pass A is used by two slots.
constexpr uint32_t PASSES = 0x4C, A = 0x90, B = 0xE8, PSTEX = 0x140, VSTEX = 0x170, PSDATA = 0x180,
                   VSDATA = 0x1A0, SPEC = 0x1B0, BYTES = 0x1F8;
constexpr uint32_t THING = 61;

inline std::vector<Part> fixture() {
    Part r{10, 7, std::vector<char>(BYTES)}, x{0, THING, std::vector<char>(16)};
    for (uint32_t i = 0; i < BYTES; ++i) r.bytes[i] = char(i);
    auto put = [&](uint32_t offset, std::vector<uint32_t> words) {
        for (uint32_t v : words) { r.put(offset, v); offset += 4; }
    };
    put(PASSES, std::vector<uint32_t>(16));
    r.local(PASSES + 3 * 4, A);
    r.local(PASSES + 7 * 4, B);
    r.local(PASSES + 8 * 4, A);

    // shaders, dword10, {byte, countB, endA, beginB}, textures, rows, data, the same for vs, row ranges, specs
    put(A, {0, 0, 0, 0, 0x5A5A5A5A, 0x02010112, 0, 2, 0, 0x01010022, 0, 1, 0, 0x04030201, 0, 0, 0, 0, 0, 0, 0, 0});
    r.cross(A, 1, 0);
    r.cross(A + 4, 1, 4);
    r.local(A + 0x18, PSTEX);
    r.local(A + 0x20, PSDATA);
    r.local(A + 0x28, VSTEX);
    r.local(A + 0x30, VSDATA);
    r.local(A + 0x38, SPEC);
    r.local(A + 0x3C, SPEC);
    put(B, std::vector<uint32_t>(22));
    r.cross(B + 4, 1, 4);
    r.local(B + 0x54, SPEC);

    // texture, float, category, {kind, slot, filter}: own, from the scene, from the instance
    put(PSTEX, {0, 0x3F800000, 0x11, 0x00020000});
    put(PSTEX + 16, {0, 0x40000000, 0x12, 0x0003010C});
    put(PSTEX + 32, {0, 0x40400000, 0x13, 0x00040FE4});
    r.cross(PSTEX, 1, 8);
    r.byId(PSTEX + 16, 0, 999); // absent texture
    put(VSTEX, {0, 0, 0, 0x00010300});
    r.cross(VSTEX, 1, 12);
    // Two inputs. The second is an alternative for the first.
    put(SPEC, {0x5001, 0x5002, 2, 0});
    put(SPEC + 16 + 4, {1});
    put(SPEC + 16 + 28 + 4, {UINT32_MAX});
    return {r, x};
}
}
