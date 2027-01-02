#include "render.h"
#include "fixtures.h"
#include "cdcRender/CommonRenderDevice.h"
#include "cdcRender/TerrainConvert.h"
#include "cdcRender/VertexDeclaration.h"

// Stands in for PCDX11RenderTerrain, without creating GPU buffers.
struct TestTerrain final : IRenderTerrain {
    std::unique_ptr<char[]> bytes, original;
    uint32_t size;
    NativeTerrain converted;
    explicit TestTerrain(uint32_t size) : bytes(new char[size]), size(size) { ++live; }
    ~TestTerrain() { --live; }
    void resFree() override { delete this; }
    void resFill(void* src, uint32_t n, uint32_t offset) override { std::memcpy(bytes.get() + offset, src, n); }
    char* resGetBuffer() override { return bytes.get(); }
    void resConstruct() override { CHECK(false); }
    Node* GetNodes() override { return const_cast<Node*>(converted.nodes); }
    uint32_t NumNodes() override { return converted.header->numNodes; }
    void recordDrawables(CommonRenderTerrainInstance*, Matrix*, const CullingFrustum*) override { CHECK(false); }
    bool resConstructResolved(const SectionRecord& record, uint32_t section) override {
        original.reset(new char[size]);
        std::memcpy(original.get(), bytes.get(), size);
        converted.vertices.resize(99);
        const bool ok = convertTerrain(record, section, converted);
        CHECK(!std::memcmp(original.get(), bytes.get(), size)); // payload untouched
        CHECK(ok || (converted.vertices.size() == 99 && !converted.header)); // so is the result on failure
        CHECK(ok == expectValid);
#ifndef ICARUS_NATIVE_RESOURCES
        // Compare against the in-place path that the engine uses.
        if (ok) {
            auto* data = reinterpret_cast<RenderTerrainData*>(bytes.get());
            relocateTerrain(data);
            compare(reinterpret_cast<char*>(data->pHeader), *data->pHeader);
        }
#endif
        return ok;
    }
    void compare(char* base, const RenderTerrainDataHeader& h) {
        const auto& c = converted;
        CHECK(c.header == &h && c.groups.size() == h.numGroups);
        for (uint32_t i = 0; i < h.numGroups; ++i) {
            const auto& a = reinterpret_cast<RenderTerrainGroup*>(base + h.groupOffset)[i];
            const auto& b = c.groups[i];
            CHECK(a.m_pMaterial == b.m_pMaterial && a.vbIndex == b.vbIndex && a.flags == b.flags);
            CHECK(a.renderPasses == b.renderPasses);
            for (int j = 0; j < 4; ++j) CHECK(a.m_pInstanceTextures[j] == b.m_pInstanceTextures[j]);
        }
        for (uint32_t i = 0; i < h.numVertexBuffers; ++i) {
            const auto& a = reinterpret_cast<RenderTerrainVertexBuffer*>(base + h.vbOffset)[i];
            const auto& b = c.vertexBuffers[i];
            CHECK(base + a.primaryVertexDataOffset == c.vertices[i] && a.pVertexDecl == b.pVertexDecl);
            CHECK(a.secondaryVertexDataOffset == b.secondaryVertexDataOffset && a.numVertices == b.numVertices);
        }
        for (uint32_t i = 0; i < h.numNodes; ++i)
            CHECK(reinterpret_cast<TerrainChunkArray**>(base + h.geomOffset)[i] == c.geometry[i]);
    }
};

RenderResource* CommonRenderDevice::createResource(uint32_t type, uint32_t size) {
    CHECK(type == 24);
    return new TestTerrain(size);
}

using namespace terrainfile;

template<class Check>
static void run(const std::vector<Part>& parts, bool valid, Check check) {
    runResource<TestTerrain>(parts, valid, 24, THING, check);
}
static void ignore(TestTerrain&, const char*) {}

int main() {
    run(fixture(), true, [](TestTerrain& terrain, const char* thing) {
        const auto& c = terrain.converted;
        const char* base = terrain.bytes.get() + at;
        CHECK((const char*)c.header == base && c.header->m_flags == 0x33221100 && c.header->dword40 == 0x43424140);
        CHECK((const char*)c.nodes == base + NODES && terrain.NumNodes() == 2 && c.nodes[1].dwordC == 0x73727170);
        CHECK((const char*)c.indices == base + INDICES && (const char*)c.extra == base + BYTES);
        CHECK(c.groups.size() == 3 && c.vertexBuffers.size() == 2 && c.vertices.size() == 2 && c.geometry.size() == 2);
        const auto& g = c.groups;
        CHECK((const char*)g[0].m_pMaterial == thing + 4 && g[0].vbIndex == 1 && g[0].flags == 0);
        CHECK(!g[1].m_pMaterial && g[1].flags == 2 && g[2].flags == 6);
        CHECK(g[0].renderPasses == 0x100A && g[1].renderPasses == 0x200 && g[2].renderPasses == 0);
        CHECK((const char*)g[0].m_pInstanceTextures[0] == thing && (const char*)g[2].m_pInstanceTextures[3] == thing);
        for (int j = 1; j < 4; ++j) CHECK(!g[0].m_pInstanceTextures[j]); // unused or absent
        const auto& b = c.vertexBuffers;
        CHECK(!b[0].pPrimaryVertexBuffer && !b[1].pPrimaryVertexBuffer);
        CHECK((const char*)b[0].pVertexDecl == base + DECLS && (const char*)b[1].pVertexDecl == base + DECL1);
        CHECK(b[0].numVertices == 3 && b[1].numVertices == 2 && b[1].secondaryVertexDataOffset == 0x61616161);
        CHECK(c.vertices[0] == base + VERTS0 && c.vertices[1] == base + VERTS1);
        CHECK(!c.geometry[0] && (const char*)c.geometry[1] == base + CHUNKS);
        const auto& chunks = *c.geometry[1];
        CHECK(chunks.m_numTerrainChunks == 2 && chunks.m_chunks[0].m_groupIndex == 2);
        CHECK(chunks.m_chunks[1].m_startIndex == 3 && chunks.m_chunks[1].m_numIndices == 3);
        CHECK(chunks.m_chunks[1].m_maxVertIndex == 1 && chunks.m_chunks[0].m_lodDataIndex == 7);
    });

    auto p = fixture(); // no geometry, groups or buffers, and neither list
    for (uint32_t count : {0x08, 0x10, 0x18, 0x24, 0x38}) p[0].put(at + count, 0);
    if (native) p[0].fixups[1].clear(); // the x86 path reads both lists unconditionally
    run(p, true, [](TestTerrain& terrain, const char*) {
        const auto& c = terrain.converted;
        CHECK(c.groups.empty() && c.vertexBuffers.empty() && c.geometry.empty());
    });

    // Each case breaks one field: {offset, value}.
    const uint32_t bad[][2] = {
        {0x04, BYTES - 0x3C}, {0x04, NODES + 1}, {0x08, 0x08000001}, // 32*n wraps
        {0x0C, BYTES - 0x5C}, {0x0C, GROUPS + 2}, {0x10, 0x08000001},
        {0x14, BYTES - 12}, {0x14, DECLS + 1}, {0x18, 0x10000001}, // 16*n wraps
        {0x18, 6}, // six minimal declarations fit, but walking them leaves the section
        {0x20, BYTES - 0x1C}, {0x20, BUFFERS + 2}, {0x24, 0x10000001},
        {0x28, BYTES - 4}, {0x28, GEOM + 2},
        {0x34, BYTES - 10}, {0x34, INDICES + 1}, {0x38, 7}, {0x38, 0x80000001}, {0x38, 5}, // chunk exceeds 5 indices
        {0x3C, BYTES + 1},
        {GROUPS, 2}, {GROUPS, UINT32_MAX}, {GROUPS + 4, 2}, {GROUPS + 0x10, 2}, {GROUPS + 0x1C, 0xfffffffe},
        {DECL1 + 8, 0x17 | 16 << 16}, {DECL1 + 8, 2}, // no stride
        {BUFFERS + 12, 2}, {BUFFERS + 16, BYTES - 31}, {BUFFERS + 24, 5},
        {BUFFERS + 24, 0x10000001}, {BUFFERS, BYTES + 1},
        {GEOM, BYTES}, {GEOM, 0xfffffffc}, {GEOM, CHUNKS + 1}, {CHUNKS, 8},
        {CHUNKS + 4, 3 | 3 << 16}, {CHUNKS + 8, 4}, {CHUNKS + 8, UINT32_MAX},
    };
    int index = 0;
    for (auto& c : bad) {
        p = fixture();
        p[0].put(at + c[0], c[1]);
        std::printf("malformed case %d\n", index++);
        run(p, false, ignore);
    }
    p = fixture(); // truncated header
    p[0].fixups[0][1] = at + BYTES - 0x43;
    run(p, false, ignore);
    p = fixture(); // no header reference
    p[0].fixups[0].clear();
    run(p, false, ignore);
    for (uint32_t table : {0u, MATERIALS}) { // count larger than its table
        p = fixture();
        p[1].put(table, 100);
        p[0].put(at + GROUPS + (table ? 0 : 0x10), 50);
        run(p, false, ignore);
    }
    p = fixture(); // lists missing but used
    p[0].fixups[1].clear();
    run(p, false, ignore);
    std::printf("%zu-bit terrain conversion passed\n", sizeof(void*) * 8);
}
