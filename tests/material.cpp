#include "render.h"
#include "fixtures.h"
#include "cdcRender/MaterialConvert.h"
#include "cdcRender/VertexDeclaration.h"
#include <algorithm>
#include <functional>

using namespace materialfile;

#ifndef ICARUS_NATIVE_RESOURCES
// Compare against the payload that the x86 engine uses directly.
static void compareTextures(const MaterialTexRef* a, const MaterialTexRef* b, int count) {
    CHECK(!count || !std::memcmp(a, b, count * sizeof(MaterialTexRef)));
}
static void compare(const MaterialBlob& a, const MaterialBlob& b) {
    CHECK(!std::memcmp(&a, &b, PASSES));
    for (int i = 0; i < 16; ++i) {
        const auto *p = a.subMat4C[i], *c = b.subMat4C[i];
        CHECK(!p == !c);
        if (!p) continue;
        CHECK(!std::memcmp(p, c, 0x18) && !std::memcmp(&p->vsByte24, &c->vsByte24, 4) && !std::memcmp(&p->psBufferFirstRow, &c->psBufferFirstRow, 4));
        CHECK(p->psBufferSize == c->psBufferSize && p->vsBufferSize == c->vsBufferSize);
        compareTextures(p->psTextureRef, c->psTextureRef, std::max<int>(p->psRefIndexEndA, p->psRefIndexBeginB + p->psRefIndexCountB));
        compareTextures(p->vsTextureRef, c->vsTextureRef, std::max<int>(p->vsRefIndexEndA, p->vsRefIndexBeginB + p->vsRefIndexCountB));
        CHECK(!p->psBufferSize || !std::memcmp(p->psBufferData, c->psBufferData, p->psBufferSize * 16));
        CHECK(!p->vsBufferSize || !std::memcmp(p->vsBufferData, c->vsBufferData, p->vsBufferSize * 16));
        for (int j = 0; j < 8; ++j) {
            const auto *s = p->vsLayout[j], *t = c->vsLayout[j];
            CHECK(!s == !t && (!s || !std::memcmp(s, t, sizeof(ShaderInputSpec) + s->numAttribs * sizeof(ShaderInputElem))));
        }
    }
}
#endif

// Holds the payload like MaterialSection, without creating a device material.
struct TestSection final : GenericSection {
    NativeMaterial converted;
    std::vector<char> original;
    int constructed = 0;
    bool constructResolved(uint32_t id, const SectionRecord& record, uint32_t section) override {
        ++constructed;
        converted.blob.m_id = 1;
        const bool ok = convertMaterial(record, section, converted);
        CHECK(ok == expectValid && (ok || (converted.blob.m_id == 1 && converted.passes.empty())));
        const auto* payload = static_cast<const char*>(GetBasePointer(id));
        if (native) CHECK(!std::memcmp(payload, original.data(), original.size())); // untouched
#ifndef ICARUS_NATIVE_RESOURCES
        if (ok) compare(*reinterpret_cast<const MaterialBlob*>(payload), converted.blob);
#endif
        return ok;
    }
};

using Check = std::function<void(const MaterialBlob&, const char*)>;
static void run(const std::vector<Part>& parts, bool valid, const Check& check = {}) {
    GenericSection generic;
    TestSection materials;
    ResolveSection* handlers[16]{};
    handlers[0] = &generic;
    handlers[10] = &materials;
    const auto bytes = build(parts);
    drm::Plan plan;
    CHECK(drm::decode(bytes.data(), bytes.size(), plan));
    materials.original.assign(bytes.begin() + plan.sections[0].payload, bytes.begin() + plan.sections[0].payload + plan.sections[0].size);
    expectValid = valid;
    const char* thing = nullptr;
    {
        SectionRecord record;
        auto copy = bytes;
        CHECK(record.load<storage>(plan, copy.data(), handlers, 1, [](uint32_t, ResolveSection&, uint32_t) {}) == valid);
        CHECK(materials.constructed == 1);
        if (valid) thing = static_cast<char*>(generic.GetBasePointer(generic.FindResource(THING)));
    }
    CHECK(materials.FindResource(7) == UINT32_MAX);
    // The payload is gone, but the material does not refer to it.
    if (valid && check) check(materials.converted.blob, thing);
}

// Move or remove a pointer within the material
static void link(Part& part, uint32_t site, uint32_t offset) {
    auto& f = part.fixups[0];
    for (size_t i = 0; i < f.size(); i += 2)
        if (f[i] == site) { f[i + 1] = offset; return; }
    CHECK(false);
}
static void unlink(Part& part, uint32_t site) {
    auto& f = part.fixups[0];
    for (size_t i = 0; i < f.size(); i += 2)
        if (f[i] == site) { f.erase(f.begin() + i, f.begin() + i + 2); return; }
    CHECK(false);
}

int main() {
    run(fixture(), true, [](const MaterialBlob& m, const char* thing) {
        const auto is = [&](const void* p, int offset) { return static_cast<const char*>(p) == thing + offset; };
        CHECK(m.m_id == 0x07060504 && m.blendStateC == 0x0f0e0d0c && m.dword18 == 0x1b1a1918 && m.alphaThreshold == 0x29);
        CHECK(m.stencilSettings34.m_hiStencil == 0x43424140 && m.dword48 == 0x4b4a4948);
        const auto *a = m.subMat4C[3], *b = m.subMat4C[7];
        CHECK(a && b && m.subMat4C[8] == a);
        for (int i : {0, 1, 2, 4, 5, 6, 9, 15}) CHECK(!m.subMat4C[i]);

        CHECK(is(a->shaderPixel, 0) && is(a->shaderVertex, 4) && !a->shaderHull && !a->shaderDomain && a->dword10 == 0x5a5a5a5a);
        CHECK(a->psByte14 == 0x12 && a->psRefIndexCountB == 1 && a->psRefIndexEndA == 1 && a->psRefIndexBeginB == 2);
        CHECK(is(a->psTextureRef[0].tex, 8) && !a->psTextureRef[1].tex && !a->psTextureRef[2].tex);
        CHECK(a->psTextureRef[1].unknown4 == 2.0f && a->psTextureRef[1].dword8 == 0x12);
        CHECK(a->psTextureRef[2].fallbackIndex == 0xe4 && a->psTextureRef[2].slotIndex == 15 && a->psTextureRef[2].filter == 4);
        CHECK(a->psBufferSize == 2 && uint8_t(a->psBufferData[0]) == 0x80 && uint8_t(a->psBufferData[31]) == 0x9f);
        CHECK(a->vsByte24 == 0x22 && is(a->vsTextureRef[0].tex, 12) && a->vsTextureRef[0].slotIndex == 3);
        CHECK(a->vsBufferSize == 1 && uint8_t(a->vsBufferData[15]) == 0xaf);
        CHECK(a->psBufferFirstRow == 1 && a->psBufferNumRows == 2 && a->vsBufferFirstRow == 3 && a->vsBufferNumRows == 4);

        const auto* spec = a->vsLayout[0];
        CHECK(spec && spec == a->vsLayout[1] && spec == b->vsLayout[7] && !a->vsLayout[2]);
        CHECK(spec->hash0 == 0x5001 && spec->numAttribs == 2 && spec->attr[0].nextAttribIndex == 1);
        CHECK(!b->shaderPixel && is(b->shaderVertex, 4) && !b->psTextureRef && !b->psBufferData && !b->vsBufferData);
    });

    // Optional parts
    auto edited = [](const std::function<void(Part&)>& edit) { auto parts = fixture(); edit(parts[0]); return parts; };
    run(edited([](Part& p) { for (uint32_t s : {3, 7, 8}) unlink(p, PASSES + s * 4); }), true,
        [](const MaterialBlob& m, const char*) { for (auto* pass : m.subMat4C) CHECK(!pass); });
    run(edited([](Part& p) { unlink(p, A + 0x38); unlink(p, A + 0x3C); unlink(p, B + 0x54); auto& f = p.fixups[1]; f.erase(f.begin(), f.begin() + 2); }), true,
        [](const MaterialBlob& m, const char*) { CHECK(!m.subMat4C[3]->vsLayout[0] && !m.subMat4C[3]->shaderPixel && m.subMat4C[3]->shaderVertex); });
    run(edited([](Part& p) { p.put(A + 0x14, 0); unlink(p, A + 0x18); p.put(A + 0x1C, 0); unlink(p, A + 0x20); }), true);
    run(edited([](Part& p) { p.put(SPEC + 8, 0); }), true);

    const std::function<void(Part&)> malformed[] = {
        [](Part& p) { link(p, PASSES + 12, BYTES - 0x54); },              // pass past the end
        [](Part& p) { link(p, PASSES + 28, B + 2); },                     // misaligned pass
        [](Part& p) { link(p, A + 0x18, PSTEX + 1); },                    // misaligned textures
        [](Part& p) { link(p, A + 0x38, SPEC - 2); },
        [](Part& p) { unlink(p, A + 0x18); },                             // missing textures
        [](Part& p) { unlink(p, A + 0x28); },
        [](Part& p) { link(p, A + 0x18, BYTES - 0x20); },                 // textures past the end
        [](Part& p) { p.put(A + 0x14, 0x02FF0112); },
        [](Part& p) { p.put(A + 0x14, 0x0201FF12); },
        [](Part& p) { p.put(PSTEX + 12, 0x00001000); }, // slot 16
        [](Part& p) { p.put(VSTEX + 12, 0x00000400); },                   // vertex slot 4
        [](Part& p) { p.put(PSTEX + 16 + 12, 0x0000010D); },              // scene texture 13
        [](Part& p) { p.put(PSTEX + 32 + 12, 0x00000100); },              // instance texture 0
        [](Part& p) { p.put(PSTEX + 32 + 12, 0x00000105); },              // instance texture 5
        [](Part& p) { p.put(A + 0x1C, 33); },                             // more rows than the buffer
        [](Part& p) { p.put(A + 0x1C, UINT32_MAX); },
        [](Part& p) { p.put(A + 0x2C, 6); },                              // rows past the end
        [](Part& p) { unlink(p, A + 0x20); },
        [](Part& p) { unlink(p, A + 0x30); },
        [](Part& p) { p.put(A + 0x34, 0x04030207); },                     // instance rows 7..9
        [](Part& p) { p.put(A + 0x34, 0x05040201); },
        [](Part& p) { p.put(SPEC + 8, 3); },                              // more inputs than bytes
        [](Part& p) { p.put(SPEC + 8, UINT32_MAX); },
        [](Part& p) { link(p, A + 0x38, BYTES - 8); },
        [](Part& p) { p.put(SPEC + 16 + 4, 2); },                         // alternative out of range
        [](Part& p) { p.put(SPEC + 16 + 28 + 4, 0); },                    // alternatives form a cycle
        [](Part& p) { p.put(SPEC + 16 + 4, 0); },
    };
    for (const auto& edit : malformed) run(edited(edit), false);
    {
        auto parts = fixture();
        parts[0] = Part{10, 7, std::vector<char>(0x88)};
        run(parts, false); // shorter than the header
    }
    std::printf("%zu-bit materials passed\n", sizeof(void*) * 8);
}
