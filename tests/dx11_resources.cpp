#include "dx11.h"
#include "fixtures.h"
#include "cdcRender/CommonRenderModelInstance.h"
#include "cdcRender/PCDX11RenderModel.h"
#include "cdcRender/PCDX11RenderTerrain.h"
#include "cdcRender/PCDX11StaticPool.h"
#include "cdcRender/buffers/PCDX11StaticIndexBuffer.h"
#include "cdcRender/buffers/PCDX11StaticVertexBuffer.h"

// Loads synthetic DRMs into the engine's own DX11 classes on the WARP software
// device, then reads the GPU buffers back. Nothing is drawn.

static std::vector<char> readBuffer(ID3D11Buffer* source, uint32_t offset, uint32_t size) {
    D3D11_BUFFER_DESC desc{};
    source->GetDesc(&desc);
    CHECK(offset <= desc.ByteWidth && size <= desc.ByteWidth - offset);
    desc.ByteWidth = size;
    desc.Usage = D3D11_USAGE_STAGING;
    desc.BindFlags = 0;
    desc.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
    ID3D11Buffer* staging = nullptr;
    CHECK(SUCCEEDED(deviceManager->getD3DDevice()->CreateBuffer(&desc, nullptr, &staging)));
    const D3D11_BOX box{offset, 0, 0, offset + size, 1, 1};
    auto* context = deviceManager->getD3DDeviceContext();
    context->CopySubresourceRegion(staging, 0, 0, 0, 0, source, 0, &box);
    D3D11_MAPPED_SUBRESOURCE map{};
    CHECK(SUCCEEDED(context->Map(staging, 0, D3D11_MAP_READ, 0, &map)));
    std::vector<char> bytes(static_cast<char*>(map.pData), static_cast<char*>(map.pData) + size);
    context->Unmap(staging, 0);
    staging->Release();
    return bytes;
}

static void checkVertices(PCDX11VertexBuffer* buffer, uint32_t stride, uint32_t count, const char* expected) {
    CHECK(buffer && buffer->getStride() == stride && buffer->method0C() == count);
    const auto bytes = readBuffer(buffer->getD3DBuffer(), buffer->getBaseVertex() * stride, stride * count);
    CHECK(!std::memcmp(bytes.data(), expected, bytes.size()));
}
static void checkIndices(PCDX11IndexBuffer* buffer, uint32_t count, const char* expected) {
    CHECK(buffer && buffer->getCount() == count);
    const auto bytes = readBuffer(buffer->getD3DBuffer(), buffer->getStartIndex() * 2, count * 2);
    CHECK(!std::memcmp(bytes.data(), expected, bytes.size()));
}

// `check` gets the resource, its original payload and the THING block.
template<class Resource, class Check>
static void run(const std::vector<Part>& parts, bool valid, uint32_t thingId, Check check) {
    GenericSection generic;
    RenderResourceSection resources;
    ResolveSection* handlers[16]{};
    handlers[0] = &generic;
    handlers[12] = &resources;
    const auto bytes = build(parts);
    drm::Plan plan;
    CHECK(drm::decode(bytes.data(), bytes.size(), plan));
    for (int pass = 0; pass < 2; ++pass) { // unload, then load again
        SectionRecord record;
        auto copy = bytes;
        CHECK(record.load<storage>(plan, copy.data(), handlers, 1, [](uint32_t, ResolveSection&, uint32_t) {}) == valid);
        auto* resource = static_cast<RenderResource*>(resources.GetBasePointer(0));
        CHECK(!resource == !valid);
        if (!valid) continue;
        const auto* thing = static_cast<char*>(generic.GetBasePointer(generic.FindResource(thingId)));
        check(*static_cast<Resource*>(resource), parts[0].bytes.data(), thing);
        if (native) CHECK(!std::memcmp(resource->resGetBuffer(), bytes.data() + plan.sections[0].payload, 4));
    }
    CHECK(!resources.GetBasePointer(0));
}

static void checkMeshes() {
    using namespace meshfile;
    auto file = fixture();
    run<PCDX11RenderModel>(file, true, THING, [](PCDX11RenderModel& model, const char* raw, const char* thing) {
        const ModelData* mesh = model.getMesh();
        CHECK(mesh && mesh->primGroups == model.primGroups && mesh->meshTable == model.modelBatches);
        CHECK(model.numPrimGroups == 2 && model.numModelBatches == 1 && model.getBoneCount() == 0x6968);
        const auto& batch = model.modelBatches[0];
        checkVertices(static_cast<PCDX11StaticVertexBuffer*>(batch.staticVertexBuffer), 12, 3, raw + at + VERTS);
        checkIndices(model.indexBuffer, 4, raw + at + INDICES);
        CHECK((const char*)model.getTab0Ext128()[0].material == thing && !model.getTab0Ext128()[1].material);
        CHECK(model.getTab0Ext16() && !model.getTab0Ext128()[0].hide);
        if (native) CHECK(!std::memcmp(model.resGetBuffer() + at, raw + at, BYTES)); // payload untouched
    });
    file[0].put(at + 0x4C, UINT32_MAX);
    run<PCDX11RenderModel>(file, true, THING, [](PCDX11RenderModel& model, const char*, const char*) {
        CHECK(model.getMesh()->vsSelect == UINT32_MAX && !model.numModelBatches && !model.indexBuffer);
    });
#ifdef ICARUS_NATIVE_RESOURCES
    file = fixture();
    file[0].put(at + GROUPS + 0x28, 2); // rejected by the converter
    run<PCDX11RenderModel>(file, false, THING, [](PCDX11RenderModel&, const char*, const char*) {});
    file = fixture(); // well formed, but more vertices than a pool buffer holds
    const uint32_t count = device->m_pStaticVertexPool->m_bufferSize / 12 + 1;
    file[0].bytes.resize(at + BYTES + count * 12);
    file[0].put(at + BATCH + 0x3C, BYTES);
    file[0].put(at + BATCH + 0x50, count);
    run<PCDX11RenderModel>(file, false, THING, [](PCDX11RenderModel&, const char*, const char*) {});
#endif
}

static void checkTerrain() {
    using namespace terrainfile;
    auto file = fixture();
    run<PCDX11RenderTerrain>(file, true, THING, [](PCDX11RenderTerrain& terrain, const char* raw, const char* thing) {
        CHECK(terrain.NumNodes() == 2 && (const char*)terrain.GetNodes() == terrain.resGetBuffer() + at + NODES);
        const auto* buffers = terrain.m_pVertexBuffers;
        checkVertices(static_cast<PCDX11VertexBuffer*>(buffers[0].pPrimaryVertexBuffer), 12, 3, raw + at + VERTS0);
        checkVertices(static_cast<PCDX11VertexBuffer*>(buffers[1].pPrimaryVertexBuffer), 16, 2, raw + at + VERTS1);
        checkIndices(terrain.indexBuffer, 6, raw + at + INDICES);
        CHECK((const char*)terrain.m_pGroups[0].m_pMaterial == thing + 4 && terrain.m_pGroups[0].renderPasses == 0x100A);
        CHECK(!terrain.m_ppGeometry[0] && terrain.m_ppGeometry[1]->m_numTerrainChunks == 2);
        CHECK((const char*)terrain.m_dword28 == terrain.resGetBuffer() + at + BYTES);
    });
    for (uint32_t count : {0x08, 0x10, 0x18, 0x24, 0x38}) file[0].put(at + count, 0); // everything empty
    run<PCDX11RenderTerrain>(file, true, THING, [](PCDX11RenderTerrain& terrain, const char*, const char*) {
        CHECK(!terrain.NumNodes() && terrain.indexBuffer && !terrain.indexBuffer->getCount());
    });
#ifdef ICARUS_NATIVE_RESOURCES
    file = fixture();
    file[0].put(at + GROUPS, 2);
    run<PCDX11RenderTerrain>(file, false, THING, [](PCDX11RenderTerrain&, const char*, const char*) {});
#endif
}

int main() {
    RangeAllocator ranges(0, 1024, 1024, 1024, 64, nullptr);
    auto *first = ranges.Alloc(128, 16);
    auto *second = ranges.Alloc(128, 16);
    CHECK(first && second && first->m_start == 0 && second->m_start == 128);
    ranges.Free(second);
    auto *reused = ranges.Alloc(896, 16);
    CHECK(reused && reused->m_start == 128);
    ranges.Free(first);
    ranges.Free(reused);
    CHECK(ranges.Alloc(1024, 16)->m_start == 0);

    createDevice();
    const auto vertices = device->m_pStaticVertexPool->m_liveAllocations;
    const auto indices = device->m_pStaticIndexPool->m_liveAllocations;
    checkMeshes();
    checkTerrain();
    CHECK(device->m_pStaticVertexPool->m_liveAllocations == vertices);
    CHECK(device->m_pStaticIndexPool->m_liveAllocations == indices);
    CHECK(deviceManager->getD3DDevice()->GetDeviceRemovedReason() == S_OK);
    std::printf("%zu-bit DX11 resources passed\n", sizeof(void*) * 8);
}
