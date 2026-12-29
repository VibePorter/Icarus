#include "builder.h"
#include "cdcRender/CommonRenderDevice.h"
#include "cdcRender/MeshData.h"
#include "cdcRender/VertexDeclaration.h"
#include "render.h"
#include "fixtures.h"

// Stands in for PCDX11RenderModel, without creating GPU buffers.
struct TestMesh final : RenderMesh {
    std::unique_ptr<char[]> bytes;
    NativeMesh converted;
    explicit TestMesh(uint32_t size) : bytes(new char[size]) { ++live; }
    ~TestMesh() { --live; }
    void resFree() override { delete this; }
    void resFill(void* src, uint32_t size, uint32_t offset) override { std::memcpy(bytes.get() + offset, src, size); }
    char* resGetBuffer() override { return bytes.get(); }
    void resConstruct() override { CHECK(false); }
    bool resConstructResolved(const SectionRecord& record, uint32_t section) override {
        converted.data.magic = 1;
        const bool ok = convertMesh(record, section, converted);
        CHECK(ok || converted.data.magic == 1); // untouched on failure
        CHECK(ok == expectValid);
#ifndef ICARUS_NATIVE_RESOURCES
        // Compare against the in-place path that the engine uses.
        if (ok) {
            auto* header = reinterpret_cast<MeshHeader*>(bytes.get());
            CHECK(relocateMesh(header) == !converted.placeholder);
            if (!converted.placeholder) compare(*header->mesh);
        }
#endif
        return ok;
    }
    void compare(const ModelData& m) {
        const auto& c = converted.data;
        CHECK(!std::memcmp(&m, &c, 0x54) && !std::memcmp(&m.primGroupCount, &c.primGroupCount, 12));
        CHECK(m.dword70 == c.dword70 && m.dword7C == c.dword7C);
        if (c.numIndices) CHECK(m.indices == c.indices);
        if (c.flags.hasBones) CHECK(m.bonesTableMaybe == c.bonesTableMaybe);
        for (uint32_t i = 0; i < c.primGroupCount; ++i)
            CHECK(!std::memcmp(&m.primGroups[i], &c.primGroups[i], sizeof(PrimGroup)));
        CHECK(!m.meshTable == !c.meshTable);
        for (uint32_t i = 0; c.meshTable && i < c.meshCount; ++i) {
            auto expected = m.meshTable[i];
            if (!c.flags.hasBones) expected.matrixGatherOffsets = nullptr; // left as an offset in place
            CHECK(!std::memcmp(&expected, &c.meshTable[i], sizeof(ModelBatch)));
        }
    }
    void mesh18() override {}
    void getBoundingSphere(float*, float*) const override {}
    void getLodDistances(float*, float*) override {}
    uint32_t getBoneCount() const override { return 0; }
    void mesh2C() override {}
    NonPersistentPGData* getTab0Ext16() override { return nullptr; }
    PersistentPGData* getTab0Ext128() override { return nullptr; }
    ModelData* getMesh() override { return &converted.data; }
    uint32_t getBoneCountIfEnabled() override { return 0; }
    void getSkeleton() override {}
};

RenderResource* CommonRenderDevice::createResource(uint32_t type, uint32_t size) {
    CHECK(type == 26);
    return new TestMesh(size);
}

using namespace meshfile;

template<class Check>
static void run(const std::vector<Part>& parts, bool valid, Check check) {
    runResource<TestMesh>(parts, valid, 26, THING, check);
}

int main() {
    run(fixture(), true, [](TestMesh& mesh, const char* thing) {
        const auto& m = mesh.converted.data;
        const auto base = uintptr_t(mesh.bytes.get()) + at;
        CHECK(m.magic == 0x6873654D && m.flags.hasBones && m.dword8 == 0x0b0a0908 && m.numIndices == 4);
        CHECK(m.vsSelect == 0x4f4e4d4c && m.matTableMaybe == 0x53525150 && m.boneCountMaybe == 0x6968);
        CHECK(m.dword6C == 0x6f6e6d6c && m.dword74 == 0x77767574 && m.dword7C == 0x7f7e7d7c);
        CHECK(m.indices == base + INDICES && m.bonesTableMaybe == base + BONETABLE && m.dword70 == base + EXTRA);
        CHECK(m.primGroupCount == 2 && m.meshCount == 1);
        for (uint32_t i = 0; i < 2; ++i) {
            const auto& g = m.primGroups[i];
            const auto tag = 0x03020100u + (0x80 + i * 0x40) * 0x01010101u;
            CHECK(g.vec0[0] == tag && g.dword24 == tag + 0x24242424 && g.dword3C == tag + 0x3c3c3c3c);
            CHECK((const char*)g.material == (i ? nullptr : thing));
            CHECK(g.dword2C == uintptr_t(thing + (i ? 8 : 4)) && g.dword34 == uintptr_t(thing + 8));
            CHECK(g.dword30 == uintptr_t(-1) && g.dword38 == uintptr_t(-1));
        }
        const auto& b = m.meshTable[0];
        CHECK(b.vertices == base + VERTS && b.format == base + DECL && b.numVertices == 3);
        CHECK(uintptr_t(b.matrixGatherOffsets) == base + GATHER && b.commonCb3_numMatrices == 2);
        CHECK(!b.staticVertexBuffer && b.dword44 == 0x47464544 && b.dword5C == 0x5f5e5d5c);
        CHECK(reinterpret_cast<const VertexDecl*>(b.format)->vertStrideA == 12);
        if (native) CHECK(drm::word(mesh.bytes.get() + at + 0x54) == GROUPS); // payload untouched
    });

    // Optional parts absent
    auto p = fixture();
    p[0].put(at + 0x04, 0);
    p[0].put(at + 0x0C, 0);
    p[0].put(at + 0x58, 0);
    p[0].put(at + 0x70, 0);
    run(p, true, [](TestMesh& mesh, const char*) {
        const auto& m = mesh.converted.data;
        CHECK(!m.meshTable && !m.indices && !m.bonesTableMaybe && !m.dword70 && m.primGroups);
    });
    p = fixture(); // without bones the matrix table is not used, even if out of range
    p[0].put(at + 0x04, 0);
    p[0].put(at + BATCH + 0x38, 0xfffffff0);
    run(p, true, [](TestMesh& mesh, const char*) { CHECK(!mesh.converted.data.meshTable[0].matrixGatherOffsets); });
    p = fixture(); // placeholder: nothing else is read
    p[0].put(at + 0x4C, UINT32_MAX);
    p[0].put(at + 0x54, 0xfffffff0);
    run(p, true, [](TestMesh& mesh, const char*) {
        CHECK(mesh.converted.placeholder && !mesh.converted.data.primGroups && !mesh.converted.data.meshTable);
    });

    // Each case breaks one field: {offset, value}.
    const uint32_t bad[][2] = {
        {0x54, BYTES - 0x7C}, {0x54, 0xfffffffc}, {0x54, GROUPS + 2}, {0x64, 6 | 1 << 16},
        {0x58, BYTES - 0x5C}, {0x64, 2 | 3 << 16},
        {0x60, BYTES - 6}, {0x60, INDICES + 1}, {0x0C, 15}, {0x0C, 0x80000001}, // 2*n wraps
        {0x5C, BYTES + 4}, {0x70, BYTES + 1},
        {GROUPS + 0x28, 2}, {GROUPS + 0x28, UINT32_MAX}, {GROUPS + 0x2C, 7}, {GROUPS + 0x38, 0xfffffffe},
        {BATCH + 0x4C, BYTES - 12}, {BATCH + 0x4C, DECL + 1}, {DECL + 8, 12 | 12 << 16}, {DECL + 8, 1}, // no stride
       
        {BATCH + 0x3C, BYTES - 35}, {BATCH + 0x50, 6}, {BATCH + 0x50, 0x55555556}, // 12*n wraps
        {BATCH + 0x38, BYTES - 4}, {BATCH + 0x34, 6},
    };
    int index = 0;
    for (auto& c : bad) {
        p = fixture();
        p[0].put(at + c[0], c[1]);
        std::printf("malformed case %d\n", index++);
        run(p, false, [](TestMesh&, const char*) {});
    }
    p = fixture(); // truncated ModelData
    p[0].fixups[0][1] = at + BYTES - 0x7F;
    run(p, false, [](TestMesh&, const char*) {});
    p = fixture(); // valid, but moved to an unaligned address
    p[0].bytes.insert(p[0].bytes.begin() + at, 2, 0);
    p[0].fixups[0][1] = at + 2;
    run(p, false, [](TestMesh&, const char*) {});
    p = fixture(); // material count larger than its table
    p[1].put(MATERIALS, 100);
    p[0].put(at + GROUPS + 0x28, 3);
    run(p, false, [](TestMesh&, const char*) {});
    p = fixture(); // no mesh reference
    p[0].fixups[0].clear();
    run(p, false, [](TestMesh&, const char*) {});
    std::printf("%zu-bit mesh conversion passed\n", sizeof(void*) * 8);
}
