#include "render.h"
#include "cdcScene/SceneCell.h"
#include "cdcScene/SceneCellGroup.h"
#include "cdcScene/SceneConvert.h"
#include <functional>

constexpr uint32_t GROUP = 0, HEADER = 0x20, NODES = 0x40, STREAMS = 0xA0, SYMBOLS = 0xC8, TABLE = 0xD0,
                   CELLS = 0x100, HEADERS = 0x1A0, TERRAIN = 0x320, INNER = 0x330, VOIDS = 0x350, NONE = 0x378, TEXT = 0x380, BYTES = 0x390;
constexpr uint32_t THING = 61, OTHER = 0x10, FILENAME = 0x24, THINGBYTES = 0x2C;
constexpr uint32_t LEAF = UINT32_MAX, NOCELL = UINT32_MAX - 1;
constexpr uint32_t cellAt(uint32_t i) { return CELLS + i * 0x28; }
constexpr uint32_t headerAt(uint32_t i) { return HEADERS + i * 0x60; }

static void put(Part& p, uint32_t at, std::vector<uint32_t> words) { for (uint32_t v : words) { p.put(at, v); at += 4; } }
static void half(Part& p, uint32_t at, uint32_t v) { p.bytes[at] = char(v); p.bytes[at + 1] = char(v >> 8); }
static uint32_t real(float v) { uint32_t w; std::memcpy(&w, &v, 4); return w; }
static void node(Part& p, uint32_t at, uint32_t axis, std::vector<uint32_t> sides) {
    put(p, at, {0, 0, 0, 0});
    p.put(at + axis * 4, real(1));
    put(p, at + 16, sides);
}

// Five cells. 0 to 2 are at the top, 1 and 2 share their data. 0 contains 3 and 4, 3 contains 2.
static std::vector<Part> fixture() {
    Part p{7, 5, std::vector<char>(BYTES)}, x{0, THING, std::vector<char>(THINGBYTES)};
    p.local(GROUP, HEADER);
    p.local(GROUP + 4, 0); // unknown, but a pointer
    p.local(GROUP + 8, NODES);
    p.local(GROUP + 0xC, STREAMS);
    p.local(GROUP + 0x10, SYMBOLS);
    p.local(GROUP + 0x14, TABLE);
    p.local(GROUP + 0x18, VOIDS);
    p.local(GROUP + 0x1C, NONE);
    put(p, HEADER, {5, 3, 3, 2, 2, 7, 8});
    node(p, NODES, 0, {1, 0, LEAF, 0});                  // x > 0 : node 1, cell 0
    node(p, NODES + 0x20, 1, {2, 0, LEAF, 0x80000000});  // y > 0 : node 2, nothing
    node(p, NODES + 0x40, 2, {LEAF, 1, 0, NOCELL});      // z > 0 : cell 1, nothing. Node 0 is never followed.
    put(p, STREAMS, {0, 3, 0, 0, 0, 0, 4, 0, 0, 0});
    p.local(STREAMS, TEXT);
    p.local(STREAMS + 0x14, TEXT + 6);
    p.cross(STREAMS + 0x14 + 0xC, 1, FILENAME);
    p.local(SYMBOLS, TEXT + 6);
    p.local(SYMBOLS + 4, TEXT + 11);
    for (uint32_t i = 0; i < 5; ++i) p.local(TABLE + i * 4, cellAt(i < 2 ? i : i - 1));
    for (uint32_t i = 0; i < 4; ++i) {
        const uint32_t c = cellAt(i), h = headerAt(i);
        p.local(c, h);
        put(p, c + 8, {i + 1, i + 2, i + 3, i + 4, i + 5});
        p.local(h, TEXT + (i ? 11 : 6));
        put(p, h + 4, {i + 0x10, i + 0x20, i + 0x30, real(1), real(2), real(3), real(4), real(5), real(6), real(7), real(8), i + 0x40});
        for (uint32_t at = 0x34; at < 0x50; at += 2) half(p, h + at, 0x100 + at);
        half(p, h + 0x42, 0);
        half(p, h + 0x44, 0);
        p.put(h + 0x54, 0x777 + i);
        p.put(h + 0x5C, 0x5C5C);
    }
    p.local(cellAt(0) + 4, TERRAIN);
    p.local(cellAt(0) + 0x1C, INNER);
    p.byId(cellAt(0) + 0x20, 0, THING); // mesh
    p.byId(cellAt(1) + 0x20, 0, 999);   // absent mesh
    p.cross(cellAt(1) + 0x24, 1, 8);    // unknown layout
    p.local(headerAt(0) + 0xC, 0);      // unknown, but a pointer
    half(p, headerAt(0) + 0x42, 1);
    half(p, headerAt(0) + 0x44, 2);
    half(p, headerAt(0) + 0x48, 3);
    half(p, headerAt(2) + 0x44, 1);
    half(p, headerAt(2) + 0x48, 2);
    p.local(headerAt(0) + 0x50, STREAMS + 0x14);
    p.local(headerAt(1) + 0x50, STREAMS + 0x14);
    p.cross(headerAt(3) + 0x50, 1, OTHER); // not in the table
    p.cross(headerAt(2) + 0x58, 1, 12);
    p.byId(TERRAIN, 0, THING);
    put(p, TERRAIN + 4, {0xF1, 0xF2, 0});
    p.put(VOIDS, 2);
    p.byId(VOIDS + 4, 0, THING);
    put(p, VOIDS + 8, {0xE1, 0xE2, 0});
    p.byId(VOIDS + 0x14, 0, 999); // absent terrain
    node(p, INNER, 2, {LEAF, 1, LEAF, 0}); // z > 0 : cell 4, cell 3
    std::memcpy(p.bytes.data() + TEXT, "first\0cell\0last", 16);
    x.put(OTHER + 4, 9);
    std::memcpy(x.bytes.data() + FILENAME, "stream", 7);
    return {p, x};
}

// Expectations for the payload used in place and for the converted group
static void check(CellGroupData& g, const char* bytes, const char* thing) {
    auto is = [](const void* a, const char* b) { return a == b; };
    CHECK(is(g.header, bytes + HEADER) && is(g.bspNodes, bytes + NODES));
    const CellStreamData& v = *g.void_terrain_maybe;
    CHECK(v.numTerrains == 2 && is(v.terrains[0].pTerrain, thing) && v.terrains[0].flags == 0xE1 && v.terrains[0].lightMask == 0xE2);
    CHECK(!v.terrains[0].pUserData && !v.terrains[1].pTerrain && g.exterior_terrain_maybe && !g.exterior_terrain_maybe->numTerrains);
    CHECK(g.header->numTotalCells == 5 && g.header->numPortalSymbols == 7);
    CHECK(!std::strcmp(g.symbols[0], "cell") && !std::strcmp(g.symbols[1], "last"));
    CHECK(!std::strcmp(g.streamgroups[0].name, "first") && !g.streamgroups[0].streamFileName && g.streamgroups[0].numCells == 3);
    CHECK(!std::strcmp(g.streamgroups[1].name, "cell") && !std::strcmp(g.streamgroups[1].streamFileName, "stream"));
    CHECK(!g.streamgroups[1].cells && !g.streamgroups[1].resolveObject);
    CHECK(g.cells[1] == g.cells[2] && g.cells[0] != g.cells[1]);
    for (uint32_t i : {0, 1, 3, 4}) {
        const uint32_t k = i < 2 ? i : i - 1;
        const CellData& c = *g.cells[i];
        const CellDataHeader& h = *c.pHeader;
        CHECK(c.dword8 == k + 1 && c.dwordC == k + 2 && c.dword10 == k + 3 && c.dword14 == k + 4 && c.dword18 == k + 5);
        CHECK(is(h.name, bytes + TEXT + (k ? 11 : 6)) && h.dword4 == k + 0x10 && h.dword8 == k + 0x20 && (!k || h.dwordC == k + 0x30));
        CHECK(h.vec10[0] == 1 && h.vec10[3] == 4 && h.vec20[0] == 5 && h.vec20[3] == 8 && h.dword30 == k + 0x40);
        CHECK(h.word34 == 0x134 && h.word3A == 0x13A && h.dword3C == 0x013E013C && h.word40 == 0x140 && h.word46 == 0x146 && h.word4E == 0x14E);
        CHECK(h.streamGroupDtp54 == 0x777 + k && h.pmatrix_or_imfref_5C == 0x5C5C);
        CHECK(is(h.dword58, k == 2 ? thing + 12 : nullptr));
        CHECK(is(c.portals, k == 1 ? thing + 8 : nullptr) && is(c.renderMesh, k == 0 ? thing : nullptr));
        CHECK(is(c.bspNodes, k == 0 ? bytes + INNER : nullptr) && !c.pTerrainData == !!k);
    }
    const CellTerrainData& t = *g.cells[0]->pTerrainData;
    CHECK(is(t.pTerrain, thing) && t.flags == 0xF1 && t.lightMask == 0xF2 && !t.pUserData);
    CHECK(g.cells[0]->pHeader->streamGroup50 == &g.streamgroups[1] && g.cells[1]->pHeader->streamGroup50 == &g.streamgroups[1]);
    CHECK(!g.cells[3]->pHeader->streamGroup50 && g.cells[4]->pHeader->streamGroup50->numCells == 9);

    // The same data can be used again
    for (int i = 0; i < 2; ++i) {
        SceneCellGroup group(nullptr, &g);
        group.Init();
        CHECK(group.getCellCount() == 5 && group.m_cells[3]->m_pCellData == g.cells[3]);
        auto find = [&](float x, float y, float z) -> int {
            Vector3 point;
            point.x = x; point.y = y; point.z = z; point.w = 0;
            auto* cell = group.GetCellFromPoint(point, false);
            for (int c = 0; c < 5; ++c) if (cell == group.m_cells[c]) return c;
            CHECK(!cell);
            return -1;
        };
        CHECK(find(1, 1, 1) == 1 && find(1, 1, -1) == -1 && find(1, -1, 1) == -1);
        CHECK(find(-1, 0, 1) == 4 && find(-1, 0, -1) == 2);
        CHECK(find(0, 0, 1) == 4); // points on a plane are behind it
    }
}

using Check = std::function<void(CellGroupData&, const char*, const char*)>;
static void run(const std::vector<Part>& parts, bool valid, const Check& check) {
    GenericSection generic, dtp;
    ResolveSection* handlers[16]{};
    handlers[0] = &generic;
    handlers[7] = &dtp;
    const auto bytes = build(parts);
    for (int i = 0; i < 2; ++i) { // unload and reload
        auto copy = bytes;
        drm::Plan plan;
        SectionRecord record;
        CHECK(drm::decode(copy.data(), copy.size(), plan));
        CHECK(record.load<storage>(plan, copy.data(), handlers, 1, [](uint32_t, ResolveSection&, uint32_t) {}));
        auto* payload = static_cast<char*>(record.get(0)->base());
        const std::vector<char> before(payload, payload + parts[0].bytes.size());
        const auto group = convertCellGroup(record, reinterpret_cast<uintptr_t>(payload));
        CHECK(!!group == valid);
        CHECK(!convertCellGroup(record, 0));
        if (valid && check) {
            const auto* thing = static_cast<char*>(record.get(1)->base());
            CHECK(!group->data.admd_maybe && (!group->data.cells || !group->data.cells[0]->pHeader->dwordC));
            check(group->data, payload, thing);
            if (!native) check(*reinterpret_cast<CellGroupData*>(payload), payload, thing);
        }
        CHECK(!std::memcmp(before.data(), payload, before.size())); // neither conversion nor use writes to it
        CHECK(!native || before == parts[0].bytes);
    }
}

int main() {
    run(fixture(), true, check);

    auto unlink = [](Part& p, uint32_t site) {
        auto& f = p.fixups[0];
        for (size_t i = 0; i < f.size(); i += 2) if (f[i] == site) { f.erase(f.begin() + i, f.begin() + i + 2); return; }
        CHECK(false);
    };
    auto move = [&](Part& p, uint32_t site, uint32_t offset) { unlink(p, site); p.local(site, offset); };
    auto edit = [&](bool valid, const std::function<void(Part&)>& change, const Check& check = {}) {
        auto parts = fixture();
        change(parts[0]);
        run(parts, valid, check);
    };

    edit(true, [&](Part& p) { // no cells at all
        put(p, HEADER, {0, 0, 0, 0, 0, 0, 0});
        for (uint32_t site : {8, 0xC, 0x10, 0x14}) unlink(p, site);
    }, [](CellGroupData& g, const char*, const char*) {
        CHECK(!g.cells && !g.symbols && !g.streamgroups && !g.bspNodes);
        SceneCellGroup group(nullptr, &g);
        group.Init();
        CHECK(!group.GetCellFromPoint(Vector3{}, false));
    });
    edit(true, [](Part& p) { p.bytes.resize(TEXT + 16); }); // text ends with the section
    edit(true, [](Part& p) { p.put(INNER + 0x14, 7); half(p, headerAt(0) + 0x44, 0); }); // BSP of a cell without children

    edit(true, [&](Part& p) { // neither, and one that ends with the section
        unlink(p, GROUP + 0x18);
        p.bytes.resize(BYTES + 4);
        move(p, GROUP + 0x1C, BYTES);
    }, [](CellGroupData& g, const char*, const char*) { CHECK(!g.void_terrain_maybe && !g.exterior_terrain_maybe->numTerrains); });

    auto pool = [&](Part& p, uint32_t second) {
        unlink(p, SYMBOLS);
        unlink(p, SYMBOLS + 4);
        p.bytes.resize(BYTES + 18);
        move(p, GROUP + 0x10, BYTES);
        p.put(BYTES + 4, second);
        std::memcpy(p.bytes.data() + BYTES + 8, "cell\0last", 10);
    };
    edit(true, [&](Part& p) { pool(p, 5); }, [](CellGroupData& g, const char*, const char*) {
        if (native) CHECK(!std::strcmp(g.symbols[0], "cell") && !std::strcmp(g.symbols[1], "last"));
    });

    int malformed = 0;
    auto bad = [&](const std::function<void(Part&)>& change) { edit(false, change); ++malformed; };
    bad([&](Part& p) { pool(p, 10); });
    bad([&](Part& p) { unlink(p, GROUP); });                              // no header
    bad([&](Part& p) { move(p, GROUP, BYTES - 0x18); });                  // header
    bad([](Part& p) { p.put(HEADER, 5000); });                            // cells
    bad([&](Part& p) { unlink(p, GROUP + 0x14); });
    bad([&](Part& p) { unlink(p, TABLE + 8); });                          // null cell
    bad([&](Part& p) { move(p, TABLE, BYTES - 0x24); });
    bad([&](Part& p) { move(p, TABLE, cellAt(0) + 2); });                 // unaligned
    bad([](Part& p) { p.put(HEADER + 4, 6); });                           // more at the top than in total
    bad([](Part& p) { p.put(HEADER + 4, 1); });                           // leaf names cell 1
    bad([](Part& p) { p.put(HEADER + 8, 2); });                           // node 2 is missing
    bad([](Part& p) { p.put(HEADER + 8, 5000); });
    bad([&](Part& p) { unlink(p, GROUP + 8); });
    bad([&](Part& p) { unlink(p, GROUP + 8); p.put(GROUP + 8, NODES); }); // offset without a relocation
    bad([](Part& p) { p.put(NODES + 0x40 + 0x1C, 0); });                  // node 2 leads back to node 0
    bad([](Part& p) { p.put(NODES + 0x20 + 0x18, 1); });                  // node 1 leads to itself
    bad([](Part& p) { p.put(HEADER + 0xC, 5000); });                      // stream groups
    bad([&](Part& p) { unlink(p, GROUP + 0xC); });
    bad([](Part& p) { p.put(HEADER + 0x10, 5000); });                     // symbols
    bad([&](Part& p) { unlink(p, STREAMS); p.put(STREAMS, TEXT); });      // name without a relocation
    bad([](Part& p) { p.bytes.resize(TEXT + 15); });                      // endless text
    bad([&](Part& p) { unlink(p, cellAt(1)); });                          // cell header
    bad([&](Part& p) { move(p, cellAt(3), BYTES - 0x5C); });
    bad([](Part& p) { half(p, headerAt(0) + 0x44, 3); });                 // children
    bad([](Part& p) { half(p, headerAt(3) + 0x44, 1); });
    bad([](Part& p) { half(p, headerAt(3) + 0x44, 1); half(p, headerAt(3) + 0x48, 0); }); // 4 contains 0
    bad([](Part& p) { half(p, headerAt(2) + 0x48, 3); });                 // 3 contains itself
    bad([](Part& p) { p.put(INNER + 0x14, 2); });                         // leaf of a cell
    bad([](Part& p) { half(p, headerAt(0) + 0x42, 4); });                 // nodes of a cell
    bad([&](Part& p) { move(p, headerAt(0) + 0x50, BYTES - 0x10); });     // stream group of a cell
    bad([&](Part& p) { move(p, cellAt(0) + 4, BYTES - 0xC); });           // terrain
    bad([](Part& p) { p.put(VOIDS, 4); });                                // terrains without a cell
    bad([](Part& p) { p.put(VOIDS, UINT32_MAX); });
    bad([&](Part& p) { move(p, GROUP + 0x1C, VOIDS + 2); });
    bad([&](Part& p) { unlink(p, GROUP + 0x1C); p.put(GROUP + 0x1C, NONE); });
    std::printf("%zu-bit scene conversion passed, %d malformed groups\n", sizeof(void*) * 8, malformed);
}
