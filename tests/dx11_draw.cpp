#include <utility>
#include "game/ui/Dx11Overlay.h"
#include "dx11.h"
#include "cdcMath/Math.h"
#include "cdcRender/CommonRenderModelInstance.h"
#include "cdcRender/PCDX11Material.h"
#include "cdcRender/PCDX11MatrixState.h"
#include "cdcRender/PCDX11RenderModel.h"
#include "cdcRender/PCDX11RenderModelInstance.h"
#include "cdcRender/PCDX11Scene.h"
#include "cdcRender/PCDX11StateManager.h"
#include "cdcRender/VertexDeclaration.h"
#include "cdcRender/surfaces/PCDX11DepthBuffer.h"
#include "cdcRender/surfaces/PCDX11RenderTarget.h"
#include "cdcRender/surfaces/PCDX11Texture.h"
#include "cdcResource/MaterialSection.h"
#include "cdcResource/ShaderLibSection.h"
#include "cdcWorld/cdcWorldTypes.h"
#include "cdcWorld/Instance.h"
#include "cdcWorld/Object.h"
#include "cdcRender/Culling/BasicPrimitives.h"
#include "game/DeferredRenderingObject.h"
#include <d3dcompiler.h>
#undef FindResource

// Loads a synthetic mesh with its materials, shaders and texture, and draws it
// through the engine's render lists, scene and passes on the WARP software
// device. Every pixel is compared with the image worked out below, which is
// the same for x86 and x64.

constexpr uint32_t WIDTH = 64, HEIGHT = 64;
enum : uint32_t { MESH = 1, OPAQUE_MAT, GLASS_MAT, VERTEXLIB, NORMALLIB, COLORLIB, GLASSLIB, TEXTURE };

// The parts of Instance that InstanceDrawable needs
uint32_t Instance::GetNumModels() { return object->numModels; }
dtp::Model **Instance::GetModels() { return object->models; }
void Instance::InitEditorPose(dtp::Model*) {}
Instance *Instance::Find(uint32_t) { return nullptr; }
namespace cdc { char *FSHelper_ReadFile(const char*); }
char *cdc::FSHelper_ReadFile(const char*) { return nullptr; }
Instance::~Instance() {} // the fixture owns its drawable and has no engine resources

static const char source[] = R"(
    cbuffer World : register(b0) { float4x4 worldViewProject; };
    cbuffer VsMaterial : register(b4) { float4 vsMaterial[2]; };
    cbuffer PsMaterial : register(b3) { float4 psMaterial[1]; };
    cbuffer Instance : register(b5) { float4 instance[8]; };
    Texture2D image : register(t0);
    SamplerState pointSampler : register(s0);

    void vertex(float3 pos : POSITION, float2 uv : TEXCOORD0, out float2 outUv : TEXCOORD0, out float4 outPos : SV_Position) {
        outUv = uv;
        outPos = mul(worldViewProject, float4(pos * vsMaterial[0].xyz + vsMaterial[1].xyz + instance[2].xyz, 1));
    }
    float4 normal() : SV_Target { return float4(0.5, 0.5, 1, 1); }
    float4 color(float2 uv : TEXCOORD0) : SV_Target {
        return image.Sample(pointSampler, uv) * psMaterial[0] + instance[1];
    }
    float4 glass() : SV_Target { return psMaterial[0]; }
)";

static void put(Part& part, uint32_t at, std::initializer_list<uint32_t> words) {
    for (uint32_t v : words) { part.put(at, v); at += 4; }
}
static void putFloats(Part& part, uint32_t at, std::initializer_list<float> values) {
    for (float f : values) { uint32_t v; std::memcpy(&v, &f, 4); part.put(at, v); at += 4; }
}

// Shader library: type, then a table of offsets relative to the table itself.
static Part shaderLib(uint32_t id, uint32_t type, const char* entry) {
    ID3DBlob *code = nullptr, *errors = nullptr;
    if (FAILED(D3DCompile(source, sizeof(source) - 1, nullptr, nullptr, nullptr, entry, type ? "ps_5_0" : "vs_5_0", 0, 0, &code, &errors)))
        std::fprintf(stderr, "%s\n", errors ? static_cast<const char*>(errors->GetBufferPointer()) : entry);
    CHECK(code);
    constexpr uint32_t shaders = 8, table = 4, wrapper = 8 + shaders * 4;
    const uint32_t size = 16 + uint32_t(code->GetBufferSize());
    Part part{9, id, std::vector<char>((table + wrapper + size + 3) & ~3u)};
    put(part, 0, {type, shaders * 4, size});
    for (uint32_t i = 0; i < shaders; ++i) part.put(table + 8 + i * 4, i ? UINT32_MAX : wrapper);
    put(part, table + wrapper, {0xBAADF00D, size});
    std::memcpy(part.bytes.data() + table + wrapper + 16, code->GetBufferPointer(), code->GetBufferSize());
    code->Release();
    return part;
}

// Header, one pass, texture reference, constants and input spec. The pass is used by all `slots`.
struct MaterialSpec {
    uint32_t id, blend, writeMask;
    float tint[4], scale[3], offset[3];
};
static Part material(const MaterialSpec& m) {
    constexpr uint32_t PASS = 0x90, NORMALPASS = 0xE8, TEX = 0x140, PS = 0x150, VS = 0x160, SPEC = 0x180;
    Part part{10, m.id, std::vector<char>(SPEC + 16 + 3 * 28)};
    put(part, 4, {m.id, m.writeMask, m.blend});
    part.put(0x18, 0x80); // double sided
    const bool opaque = m.id == OPAQUE_MAT;
    for (uint32_t pass : {PASS, NORMALPASS}) {
        const bool color = pass == PASS;
        part.byId(pass, 9, !color ? NORMALLIB : opaque ? COLORLIB : GLASSLIB);
        part.byId(pass + 4, 9, VERTEXLIB);
        if (color) {
            if (opaque) {
                part.put(pass + 0x14, 0x01010000); // one texture of its own
                part.local(pass + 0x18, TEX);
            }
            part.put(pass + 0x1C, 1);
            part.local(pass + 0x20, PS);
        }
        part.put(pass + 0x2C, 2);
        part.local(pass + 0x30, VS);
        part.put(pass + 0x34, color ? 0x01020101 : 0x01020000); // instance rows: pixel 1, vertex 2
        part.local(pass + 0x38, SPEC);
    }
    if (opaque) {
        part.local(0x4C + 3 * 4, PASS);
        part.local(0x4C + 7 * 4, NORMALPASS);
    } else
        part.local(0x4C + 8 * 4, PASS);
    part.byId(TEX, 5, TEXTURE);
    putFloats(part, PS, {m.tint[0], m.tint[1], m.tint[2], m.tint[3]});
    putFloats(part, VS, {m.scale[0], m.scale[1], m.scale[2], 0, m.offset[0], m.offset[1], m.offset[2], 0});
    // Position, then a texture coordinate that the mesh only has under the alternative name.
    put(part, SPEC, {0x5000 + m.id, 0, 3, 0});
    put(part, SPEC + 16, {VertexElem::kPosition, UINT32_MAX, 1});
    put(part, SPEC + 16 + 28, {0x12345678, 2, 10});
    put(part, SPEC + 16 + 56, {VertexElem::kTexcoord1, UINT32_MAX, 10 | 4 << 16});
    return part;
}

static std::vector<Part> scene() {
    // 2x2 texels from the bottom left: red green / blue white
    Part texture{5, TEXTURE, std::vector<char>(28 + 16)};
    texture.resourceType = 5;
    put(texture, 0, {0x39444350, 21, 16, 0, 2 | 2 << 16, 0});
    // Wrap mode 1. A sampler with filter 0 and wrap mode 0 would never be created,
    // since PCDX11StateManager::reset leaves its cache at those values.
    texture.put(24, 1 | uint32_t(kTextureClass2D) << 16);
    put(texture, 28, {0xFFFF0000, 0xFF00FF00, 0xFF0000FF, 0xFFFFFFFF});

    constexpr uint32_t at = 0x20, GROUPS = 0x80, BATCH = 0x100, DECL = 0x160, VERTS = 0x180, INDICES = 0x1D0, BYTES = 0x1E8;
    Part mesh{12, MESH, std::vector<char>(at + BYTES + 32)};
    mesh.resourceType = 26;
    const uint32_t tables = at + BYTES;
    auto word = [&](uint32_t offset, uint32_t v) { mesh.put(at + offset, v); };
    mesh.local(0, at);
    mesh.local(4, tables);
    mesh.local(8, tables + 8);
    put(mesh, tables + 8, {2});
    mesh.byId(tables + 12, 10, OPAQUE_MAT);
    mesh.byId(tables + 16, 10, GLASS_MAT);
    word(0x00, 0x6873654D);
    word(0x0C, 12);
    putFloats(mesh, at + 0x20, {0, 0, 0, 0, 1, 1, 1, 0}); // bounding box
    word(0x54, GROUPS);
    word(0x58, BATCH);
    word(0x60, INDICES);
    word(0x64, 2 | 1 << 16);
    for (uint32_t i = 0; i < 2; ++i) {
        const uint32_t g = GROUPS + i * 0x40;
        word(g + 0x10, i * 6);
        word(g + 0x14, 2);
        word(g + 0x28, i);
        for (uint32_t k = 0x2C; k < 0x3C; k += 4) word(g + k, UINT32_MAX);
    }
    putFloats(mesh, at + BATCH, {0, 100, 0, 100});
    word(BATCH + 0x30, 2);
    word(BATCH + 0x3C, VERTS);
    word(BATCH + 0x4C, DECL);
    word(BATCH + 0x50, 4);
    put(mesh, at + DECL, {0x6000, 0, 2 | 20 << 16, 0, VertexElem::kPosition, 0 | 2 << 16, VertexElem::kTexcoord1, 12 | 1 << 16});
    putFloats(mesh, at + VERTS, {0,0,0, 0,0,  1,0,0, 1,0,  0,1,0, 0,1,  1,1,0, 1,1});
    const uint16_t indices[] = {0, 1, 2, 2, 1, 3, 0, 2, 1, 1, 2, 3}; // the same quad with both windings
    std::memcpy(mesh.bytes.data() + at + INDICES, indices, sizeof(indices));

    return {
        mesh,
        material({OPAQUE_MAT, 0x7010010, 15, {1, 0, 1, 1}, {2, 2, 1}, {-1.5f, -0.5f, 0}}),
        material({GLASS_MAT, 0x6540541, 7, {1, 0, 0, 0.2f}, {0.75f, 0.5f, 1}, {0, 0.125f, -1}}),
        shaderLib(VERTEXLIB, 0, "vertex"),
        shaderLib(NORMALLIB, 1, "normal"),
        shaderLib(COLORLIB, 1, "color"),
        shaderLib(GLASSLIB, 1, "glass"),
        texture,
    };
}

struct Handlers {
    GenericSection generic;
    MaterialSection materials;
    ShaderLibSection shaders;
    RenderResourceSection textures, meshes;
    ResolveSection* table[16]{};
    Handlers() {
        table[0] = &generic;
        table[5] = &textures;
        table[9] = &shaders;
        table[10] = &materials;
        table[12] = &meshes;
    }
    bool load(SectionRecord& record, const std::vector<Part>& parts) {
        auto bytes = build(parts);
        drm::Plan plan;
        CHECK(drm::decode(bytes.data(), bytes.size(), plan));
        return record.load<storage>(plan, bytes.data(), table, 1, [](uint32_t, ResolveSection&, uint32_t) {});
    }
    void checkEmpty() {
        for (uint32_t id = MESH; id <= TEXTURE; ++id)
            for (ResolveSection* section : table)
                CHECK(!section || section->FindResource(id) == UINT32_MAX);
        CHECK(!materials.GetBasePointer(OPAQUE_MAT) && !materials.GetResolveBasePointer(OPAQUE_MAT));
        CHECK(materials.FindResource(OPAQUE_MAT) == UINT32_MAX); // lookups insert nothing
    }
};

using Image = std::vector<uint32_t>; // 0xAABBGGRR, top row first

static Image read(PCDX11RenderTarget* target) {
    auto* context = deviceManager->getD3DDeviceContext();
    D3D11_TEXTURE2D_DESC desc{};
    static_cast<ID3D11Texture2D*>(target->getTextureResource())->GetDesc(&desc);
    CHECK(desc.Width == WIDTH && desc.Height == HEIGHT && desc.Format == DXGI_FORMAT_R8G8B8A8_UNORM);
    desc.Usage = D3D11_USAGE_STAGING;
    desc.BindFlags = 0;
    desc.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
    ID3D11Texture2D* staging = nullptr;
    CHECK(SUCCEEDED(deviceManager->getD3DDevice()->CreateTexture2D(&desc, nullptr, &staging)));
    context->CopyResource(staging, target->getTextureResource());
    D3D11_MAPPED_SUBRESOURCE map{};
    CHECK(SUCCEEDED(context->Map(staging, 0, D3D11_MAP_READ, 0, &map)));
    Image image(WIDTH * HEIGHT);
    for (uint32_t y = 0; y < HEIGHT; ++y)
        std::memcpy(&image[y * WIDTH], static_cast<char*>(map.pData) + y * map.RowPitch, WIDTH * 4);
    context->Unmap(staging, 0);
    staging->Release();
    return image;
}

static const Matrix identity{{{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}, {0, 0, 0, 1}}};

// The camera looks along z with a field of view of 90 degrees, so x/z and y/z
// span the image. The opaque quad is at z = 2 and the glass quad at z = 1.
static Image draw(RenderMesh* mesh, PCDX11RenderTarget* target, PCDX11DepthBuffer* depth, float shift, InstanceDrawable* drawable = nullptr) {
    device->resetRenderLists(1.f / 60);
    device->beginRenderList(nullptr);
    for (const bool srgb : {false, true}) { // what postprocessing draws into, asked for through the general class
        CommonRenderDevice* general = device;
        auto* frame = static_cast<PCDX11RenderTarget*>(general->createFrameTarget(srgb));
        CHECK(frame && frame->getRenderTargetView());
        D3D11_RENDER_TARGET_VIEW_DESC made{};
        frame->getRenderTargetView()->GetDesc(&made);
        CHECK(made.Format == (srgb ? DXGI_FORMAT_B8G8R8A8_UNORM_SRGB : DXGI_FORMAT_B8G8R8A8_UNORM));
    }
    RenderViewport viewport{};
    viewport.nearz = 0.5f;
    viewport.farz = 10;
    viewport.fov = 1.57079633f;
    viewport.aspect = 1;
    viewport.viewMatrix = identity;
    viewport.mask = 1 << kPassIndexNormal | 1 << kPassIndexComposite | 1 << kPassIndexTranslucent;
    CommonScene* scene = device->createSubScene(&viewport, target, depth, nullptr, nullptr);
    scene->viewMatrix = identity;
    scene->m_clearColor = 0xFF0000FF; // blue

    auto* instance = static_cast<PCDX11RenderModelInstance*>(drawable ? drawable->getSelectedRMI() : device->createRenderModelInstance(mesh));
    instance->baseMask = viewport.mask;
    auto* params = instance->accessInstanceData()->instanceParams;
    params[1] = Vector4{0, 1, 0, 0};
    params[2] = Vector4{-0.5f + shift, -0.25f, 0, 0};
    Matrix world = identity;
    world.m[3][0] = 0.5f;
    world.m[3][2] = 2;
    PCDX11MatrixState pose(device);
    if (drawable) {
        drawable->draw(&world, 0);
    } else {
        pose.resize(1);
        std::memcpy(pose.poseData->getMatrix(0), &world, sizeof(world));
        instance->recordDrawables(&pose);
    }

    device->finishScene();
    device->endRenderList();
    device->drawRenderLists();
    if (!drawable)
        delete instance;
    return read(target);
}

static Image expected(uint32_t shift) { // of the opaque quad, in pixels
    constexpr uint32_t red = 0x0000FF, green = 0x00FF00, blue = 0xFF0000, alpha = 0xFF000000;
    Image image(WIDTH * HEIGHT, alpha | blue);
    auto fill = [&](uint32_t x0, uint32_t x1, uint32_t y0, uint32_t y1, auto color) {
        for (uint32_t y = y0; y < y1; ++y)
            for (uint32_t x = x0; x < x1; ++x) image[y * WIDTH + x] = color(image[y * WIDTH + x], x, y);
    };
    // The tint removes green from each texel and the instance parameter adds it everywhere.
    fill(8 + shift, 40 + shift, 12, 44, [&](uint32_t, uint32_t x, uint32_t y) {
        const bool right = x >= 24 + shift, top = y < 28;
        return alpha | green | (top ? blue : 0) | (right == top ? red : 0);
    });
    // One fifth red over four fifths of the image. Channels are 0 or 255 before.
    fill(32 + 2 * shift, 56 + 2 * shift, 20, 36, [&](uint32_t c, uint32_t, uint32_t) {
        return alpha | (c & red ? 255 : 51) | (c & green ? 204 << 8 : 0) | (c & blue ? 204 << 16 : 0);
    });
    return image;
}

static void compare(const Image& image, const Image& wanted) {
    uint32_t wrong = 0;
    for (uint32_t i = 0; i < image.size(); ++i)
        if (image[i] != wanted[i] && wrong++ < 8)
            std::fprintf(stderr, "pixel %u,%u is %08x instead of %08x\n", i % WIDTH, i / WIDTH, image[i], wanted[i]);
    CHECK(!wrong);
}

// The model of an object is drawn, unless the object says that it is not for the game.
static void drawObject(RenderMesh* mesh, PCDX11RenderTarget* target, PCDX11DepthBuffer* depth) {
    dtp::Model model{}, *models = &model;
    model.renderMesh = mesh;
    auto data = std::make_unique<dtp::ObjectBaseData>();
    std::memset(static_cast<void*>(data.get()), 0, sizeof(*data));
    Object object{};
    object.dtpData = data.get();
    object.models = &models;
    object.numModels = 1;
    Instance storage{};
    auto* instance = &storage;
    instance->object = &object;
    InstanceDrawable drawable(instance);
    compare(draw(mesh, target, depth, 0, &drawable), expected(0));
    data->dword0 = 0x80000;
    compare(draw(mesh, target, depth, 0.25f, &drawable), expected(0)); // without drawables, passes do not even clear
    data->dword0 = ~0x80000u;
    compare(draw(mesh, target, depth, 0.25f, &drawable), expected(4));

    // The culling volume of a light has the size that is drawn: three axes, one for all, or a cone.
    auto light = std::make_unique<DeferredRenderingExtraData>();
    std::memset(static_cast<void*>(light.get()), 0, sizeof(*light));
    light->scale[0] = 100;
    light->scale[1] = 2;
    light->scale[2] = 3;
    light->angle88 = 89; // half of it has a tangent of 1, as the code divides by 356
    instance->introData = light.get();
    DeferredRenderingObject::Drawable lightDrawable(instance);
    BasicCullingVolume plain, volume;
    drawable.GetBoundingVolume(&plain);
    light->animations.rotations = 1; // such a light needs room to turn
    lightDrawable.GetBoundingVolume(&volume);
    CHECK(volume.m_type == kVolumeBox && volume.m_data.box.m_exY.y > plain.m_data.box.m_exX.x * 100 && volume.m_data.box.m_exX.x == volume.m_data.box.m_exZ.z);
    light->animations.rotations = 0;
    const float sizes[3][3] = {{100, 2, 3}, {100, 100, 100}, {100, 100, 100}};
    for (uint8_t mode = 0; mode < 3; mode++) {
        light->scaleModeE1 = mode;
        lightDrawable.GetBoundingVolume(&volume);
        CHECK(plain.m_type == kVolumeBox && volume.m_type == kVolumeBox && plain.m_data.box.m_exX.x > 0);
        CHECK(std::abs(volume.m_data.box.m_exX.x - plain.m_data.box.m_exX.x * sizes[mode][0]) < 0.01f);
        CHECK(std::abs(volume.m_data.box.m_exY.y - plain.m_data.box.m_exY.y * sizes[mode][1]) < 0.01f);
        CHECK(std::abs(volume.m_data.box.m_exZ.z - plain.m_data.box.m_exZ.z * sizes[mode][2]) < 0.01f);
    }
}

// What movies, videos and screens in the world use
static void overlay(CommonRenderDevice* general) {
    const auto overlay = CreateDx11Overlay(device);
    std::vector<uint8_t> pixels, read;
    for (unsigned i = 0; i < 5 * 3 * 4; ++i) pixels.push_back(uint8_t(i * 3));
    PicturePtr picture = overlay->CreatePicture(5, 3);
    CHECK(picture && picture->ForImGui() && picture->Write(pixels.data()) && picture->Read(read) && read == pixels);
    for (auto& byte : pixels) byte ^= 0x55;
    CHECK(picture->Write(pixels.data()) && picture->Read(read) && read == pixels);

    // A material keeps the picture that it shows, also after its movie is closed
    auto texture = overlay->CreateTexture();
    auto* map = static_cast<PCDX11Texture*>(texture->Map());
    CHECK(!map->getTextureResource() && !map->createShaderResourceView());
    texture->Show(picture.Get());
    void* shown = picture->ForImGui();
    picture.Reset();
    CHECK(map->getTextureResource() && map->createShaderResourceView() == shown);
    texture->Show(nullptr);
    CHECK(!map->getTextureResource() && !map->createShaderResourceView());

    auto* context = deviceManager->getD3DDeviceContext();
    const float color[] {1, 0.2f, 0, 1};
    context->ClearRenderTargetView(static_cast<PCDX11RenderTarget*>(general->getScreenTarget())->getRenderTexture11()->createRenderTargetView(), color);
    ScreenPixels screen;
    CHECK(overlay->ReadScreen(screen) && screen.width == WIDTH && screen.height == HEIGHT && screen.rgba.size() == WIDTH * HEIGHT * 4);
    for (size_t i = 0; i < screen.rgba.size(); i += 4)
        CHECK(screen.rgba[i] == 255 && screen.rgba[i + 1] == 51 && screen.rgba[i + 2] == 0);
}

int main() {
    createDevice();
    // Everything up to the first frame as in the game, only that nobody sees the window.
    CommonRenderDevice* general = device;
    CHECK(general->startFrames() && general->getScreenTarget() && general->getScreenDepth());
    CHECK(general->getScreenTarget()->getWidth() == WIDTH && general->getScreenTarget()->getHeight() == HEIGHT);
    overlay(general);
    CHECK(general->present());
    PCDX11StateManager& stateManager = *deviceManager->getStateManager();

    // The neutral topology must bind the matching DX11 topology, including
    // transitions after a cached binding.
    const std::pair<rhi::PrimitiveTopology, D3D11_PRIMITIVE_TOPOLOGY> topologies[] {
        {rhi::PrimitiveTopology::LineList, D3D11_PRIMITIVE_TOPOLOGY_LINELIST},
        {rhi::PrimitiveTopology::TriangleStrip, D3D11_PRIMITIVE_TOPOLOGY_TRIANGLESTRIP},
        {rhi::PrimitiveTopology::TriangleList, D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST},
        {rhi::PrimitiveTopology::LineList, D3D11_PRIMITIVE_TOPOLOGY_LINELIST},
    };
    for (const auto& [topology, expected] : topologies) {
        stateManager.setPrimitiveTopology(topology);
        D3D11_PRIMITIVE_TOPOLOGY actual;
        deviceManager->getD3DDeviceContext()->IAGetPrimitiveTopology(&actual);
        CHECK(actual == expected);
    }

    auto* target = device->dx11_createRenderTarget(WIDTH, HEIGHT, DXGI_FORMAT_R8G8B8A8_UNORM, 4, kTextureClass2D);
    CHECK(target && target->getRenderTexture11()->createRenderTargetView());
    auto* depth = new PCDX11DepthBuffer(WIDTH, HEIGHT, 4, DXGI_FORMAT_R24G8_TYPELESS, device);
    CHECK(depth->renderTexture.createDepthStencilView());

    // A frame holds as many pointers on x64 as on x86.
    CHECK(device->getLinear()->alloc(0x2F0000 / 4 * sizeof(void*)));
    device->getLinear()->rewind();

    Handlers handlers;
    const auto parts = scene();
    Image image;
    for (int round = 0; round < 2; ++round) { // unload, then load again
        SectionRecord first, second;
        CHECK(handlers.load(first, parts));
        CHECK(!handlers.materials.GetResolveBasePointer(OPAQUE_MAT)); // the payload went to the material
        // A library object is smaller than its section. Its range must not claim the memory behind it.
        const auto library = uintptr_t(handlers.shaders.GetBasePointer(VERTEXLIB));
        CHECK(library && !handlers.shaders.GetResolveBasePointer(VERTEXLIB) && !first.locate(library));
        auto* mesh = static_cast<RenderMesh*>(static_cast<RenderResource*>(handlers.meshes.GetBasePointer(MESH)));
        auto* material = static_cast<IMaterial*>(handlers.materials.GetBasePointer(OPAQUE_MAT));
        CHECK(mesh && material && material->GetId() == OPAQUE_MAT);
        // The engine loads a texture on first use and binds it from the next frame on.
        // Its shared constant buffers also stay unbound during the very first frame.
        draw(mesh, target, depth, 0);
        image = draw(mesh, target, depth, 0);
        compare(image, expected(0));
        drawObject(mesh, target, depth);

        // Only the instance parameter differs. Owned by the second record alone this time.
        CHECK(handlers.load(second, parts));
        CHECK(handlers.materials.GetBasePointer(OPAQUE_MAT) == material);
        first.clear();
        compare(draw(mesh, target, depth, 0.25f), expected(4));

        char junk[4]{};
        handlers.materials.HandleResourceData(OPAQUE_MAT, junk, 4, 4); // already loaded
        handlers.materials.HandleResourceData(99, junk, 4, 0);
        handlers.materials.ReleaseResource(99);
        CHECK(material->GetId() == OPAQUE_MAT && handlers.materials.FindResource(99) == UINT32_MAX);
        second.clear();
        handlers.checkEmpty();
    }
#ifdef ICARUS_NATIVE_RESOURCES
    {
        auto broken = parts;
        broken[1].put(0x90 + 0x1C, 1000); // more constants than the material holds
        SectionRecord record;
        CHECK(!handlers.load(record, broken));
        handlers.checkEmpty();
    }
#endif
    general->handleResize(WIDTH * 2, HEIGHT);
    CHECK(general->getContextWidth() == WIDTH * 2 && general->getScreenTarget()->getWidth() == WIDTH * 2 && general->getScreenDepth());
    CHECK(general->present());
    CHECK(deviceManager->getD3DDevice()->GetDeviceRemovedReason() == S_OK);
    uint32_t hash = 2166136261u;
    for (uint32_t pixel : image) hash = (hash ^ pixel) * 16777619u;
    std::printf("%zu-bit DX11 drawing passed, image %08x\n", sizeof(void*) * 8, hash);
}
