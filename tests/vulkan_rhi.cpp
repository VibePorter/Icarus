#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <d3dcompiler.h>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>
#include "rhi/Rhi.h"
#include "rhi/vulkan/Memory.h"

// Draws with the RHI on the graphics driver of this computer and reads the pixels back. Without a driver it's skipped.

using namespace cdc::rhi;
#define CHECK(x) do { if (!(x)) { std::fprintf(stderr, "line %d: %s\n", __LINE__, #x); std::exit(1); } } while (0)

static const char source[] = R"(
    cbuffer A : register(b0) { float4 tint; float4 move; };
    cbuffer B : register(b3) { float4 add; };
    Texture2D image : register(t2);
    Texture2D other : register(t5);
    TextureCube cube : register(t1);
    SamplerState pointSampler : register(s1);
    SamplerComparisonState compareSampler : register(s14);
    RWTexture2D<float4> result : register(u0);

    struct Out { float2 uv : TEXCOORD1; float4 color : COLOR; float4 pos : SV_Position; };
    Out vertex(float4 pos : POSITION, float2 uv : TEXCOORD0, float4 color : COLOR1, float4 missing : TEXCOORD7) {
        Out o;
        o.pos = float4(pos.xy + move.xy, move.z, 1) + missing;
        o.uv = uv;
        o.color = color;
        return o;
    }
    // Shaders are linked by register, so these take a part of Out from its start
    float4 plain(float2 uv : TEXCOORD1, float4 color : COLOR) : SV_Target { return color * tint; }
    float4 textured(float2 uv : TEXCOORD1) : SV_Target { return image.Sample(pointSampler, uv) + add; }
    float4 both(float2 uv : TEXCOORD1) : SV_Target { return float4(image.Sample(pointSampler, uv).r, other.Sample(pointSampler, uv).r, other.Load(int3(0, 0, 1)).g, 1); }
    float4 sides(float2 uv : TEXCOORD1) : SV_Target { return cube.Sample(pointSampler, float3(uv.x < 0.5 ? -1 : 1, 0, 0)); }
    float4 compared(float2 uv : TEXCOORD1) : SV_Target { return image.SampleCmpLevelZero(compareSampler, uv, 0.5); }
    float4 position(Out o) : SV_Target { return float4(o.pos.xy / 255, 0, 1); }
    [numthreads(8, 8, 1)]
    void compute(uint3 id : SV_DispatchThreadID) { result[id.xy] = float4(image.Load(int3(id.xy, 0)).bgr, 1); }
)";

static std::vector<char> compile(const char *entry, const char *target) {
    ID3DBlob *code = nullptr, *errors = nullptr;
    if (FAILED(D3DCompile(source, sizeof(source) - 1, nullptr, nullptr, nullptr, entry, target, 0, 0, &code, &errors)))
        std::fprintf(stderr, "%s\n", errors ? static_cast<const char*>(errors->GetBufferPointer()) : entry);
    CHECK(code);
    const char *bytes = static_cast<const char*>(code->GetBufferPointer());
    std::vector<char> result(bytes, bytes + code->GetBufferSize());
    code->Release();
    return result;
}

static Device *device;
static constexpr uint32_t EDGE = 16;

static Ref<Shader> shader(Stage stage, const char *entry) {
    const auto code = compile(entry, stage == Stage::Vertex ? "vs_5_0" : stage == Stage::Pixel ? "ps_5_0" : "cs_5_0");
    auto result = Ref<Shader>::Own(device->CreateShader(stage, code.data(), code.size()));
    CHECK(result);
    return result;
}

static Ref<Texture> target(Format format = Format::RGBA8Unorm, uint32_t size = EDGE, bool storage = false) {
    TextureDesc desc;
    desc.width = desc.height = size;
    desc.format = format;
    desc.target = true;
    desc.storage = storage;
    auto result = Ref<Texture>::Own(device->CreateTexture(desc));
    CHECK(result);
    return result;
}

static std::vector<uint32_t> read(Texture *texture) {
    std::vector<uint8_t> bytes;
    CHECK(device->ReadTexture(texture, bytes) && bytes.size() == size_t(texture->Desc().width) * texture->Desc().height * 4);
    std::vector<uint32_t> pixels(bytes.size() / 4);
    std::memcpy(pixels.data(), bytes.data(), bytes.size());
    return pixels;
}

static void same(uint32_t is, uint32_t wanted, int line) {
    for (int shift = 0; shift < 32; shift += 8)
        if (std::abs(int(is >> shift & 255) - int(wanted >> shift & 255)) > 1) {
            std::fprintf(stderr, "line %d: %08x instead of %08x\n", line, is, wanted);
            std::exit(1);
        }
}
#define SAME(is, wanted) same(is, wanted, __LINE__)

struct Vertex { float x, y, u, v; uint32_t color; };
static uint32_t at(const std::vector<uint32_t>& image, uint32_t x, uint32_t y) { return image[y * EDGE + x]; }

static void freeList() {
    vulkan::FreeList list(100);
    uint64_t a, b, c, d;
    CHECK(list.Take(10, 1, a) && a == 0 && list.Take(10, 16, b) && b == 16 && list.Take(6, 1, c) && c == 10);
    CHECK(!list.Take(80, 1, d) && !list.Empty());
    list.Give(a, 10);
    list.Give(b, 10);
    list.Give(c, 6);
    CHECK(list.Empty() && list.Take(100, 1, d) && d == 0 && !list.Take(1, 1, d));
}

int main() {
    CHECK(RowBytes(Format::RGBA8Unorm, 3) == 12 && RowBytes(Format::BC1Unorm, 5) == 16 && RowBytes(Format::BC3Unorm, 4) == 16);
    CHECK(RowCount(Format::BC1Unorm, 5) == 2 && RowCount(Format::R8Unorm, 5) == 5 && IsDepth(Format::D24S8) && !IsDepth(Format::R8Unorm));
    freeList();

    std::string error;
    auto owner = CreateVulkanDevice(error, true);
    if (!owner) {
        std::printf("Skipped: %s\n", error.c_str());
        return 77;
    }
    device = owner.get();
    std::printf("%s\n", device->Name());
    {
        auto vertexCode = compile("vertex", "vs_5_0");
        auto vs = shader(Stage::Vertex, "vertex"), plain = shader(Stage::Pixel, "plain"), textured = shader(Stage::Pixel, "textured");
        const VertexAttribute attributes[] {
            {"POSITION", 0, Format::RG32Float, 0, 0},
            {"TEXCOORD", 0, Format::RG32Float, 0, VertexAttribute::kAppend},
            {"color", 1, Format::RGBA8Unorm, 0, VertexAttribute::kAppend}, // the case of the letters doesn't count
        };
        auto layout = Ref<InputLayout>::Own(device->CreateInputLayout(attributes, 3, vertexCode.data(), vertexCode.size()));
        const Vertex quad[] {{-1, 1, 0, 0, 0xFF0000FF}, {1, 1, 1, 0, 0xFF0000FF}, {-1, -1, 0, 1, 0xFF0000FF}, {1, -1, 1, 1, 0xFF0000FF},
            {-1, 1, 0, 0, 0xFF00FF00}, {1, 1, 1, 0, 0xFF00FF00}, {-1, -1, 0, 1, 0xFF00FF00}};
        const uint16_t indices[] {0, 1, 2, 2, 1, 3};
        auto vertices = Ref<Buffer>::Own(device->CreateBuffer(BufferUse::Vertex, sizeof(quad), quad));
        auto index = Ref<Buffer>::Own(device->CreateBuffer(BufferUse::Index, sizeof(indices), indices));
        auto constants = Ref<Buffer>::Own(device->CreateBuffer(BufferUse::Constant, 32, nullptr, true));
        CHECK(layout && vertices && index && constants);
        auto set = [&](float r, float g, float b, float a, float x = 0, float y = 0, float z = 0) {
            const float values[] {r, g, b, a, x, y, z, 0};
            void *to = device->Map(constants.Get());
            CHECK(to);
            std::memcpy(to, values, sizeof(values));
            device->Unmap(constants.Get());
        };
        auto state = [&](Shader *pixel, Texture *color, Texture *depth = nullptr, bool readOnly = false) {
            device->SetTargets(color, depth, readOnly);
            const auto& desc = (color ? color : depth)->Desc();
            device->SetViewport({0, 0, float(desc.width), float(desc.height), 0, 1});
            device->SetTopology(PrimitiveTopology::TriangleList);
            device->SetInputLayout(layout.Get());
            device->SetVertexBuffer(0, vertices.Get(), sizeof(Vertex));
            device->SetIndexBuffer(index.Get());
            device->SetShader(Stage::Vertex, vs.Get());
            device->SetShader(Stage::Pixel, pixel);
            device->SetConstantBuffer(Stage::Vertex, 0, constants.Get());
            device->SetConstantBuffer(Stage::Pixel, 0, constants.Get());
            device->SetDepthStencilState({.depth = depth != nullptr});
        };
        const float blue[] {0, 0, 1, 1}, black[] {0, 0, 0, 0};
        auto color = target();
        for (uint32_t pixel : read(color.Get())) CHECK(pixel == 0); // like DX11, images start empty

        // One triangle: clockwise as in DX11, and y goes up in clip space. The other half keeps the clear colour.
        device->ClearColor(color.Get(), blue);
        state(plain.Get(), color.Get());
        set(1, 1, 1, 1);
        device->Draw(3);
        auto image = read(color.Get());
        SAME(at(image, 1, 1), 0xFF0000FF);
        SAME(at(image, 13, 1), 0xFF0000FF);
        SAME(at(image, 1, 13), 0xFF0000FF);
        SAME(at(image, 14, 14), 0xFFFF0000);
        device->ClearColor(color.Get(), blue);
        device->SetRasterState({Cull::Front});
        device->Draw(3);
        SAME(at(read(color.Get()), 1, 1), 0xFFFF0000);
        device->SetRasterState({});

        // The pixel shader sees y going down
        auto position = shader(Stage::Pixel, "position");
        device->SetShader(Stage::Pixel, position.Get());
        device->DrawIndexed(6);
        image = read(color.Get());
        SAME(at(image, 3, 9), 0xFF000000 | 10 << 8 | 4);
        device->SetShader(Stage::Pixel, plain.Get());

        // Constants that change between draws of one batch, a first vertex, a scissor and half a viewport
        device->ClearColor(color.Get(), blue);
        set(1, 1, 1, 1);
        device->SetViewport({0, 0, EDGE / 2, EDGE, 0, 1});
        device->DrawIndexed(6);
        set(0.2f, 1, 1, 1);
        device->SetViewport({0, 0, EDGE, EDGE, 0, 1});
        Scissor scissor{12, -5, 100, 9};
        device->SetScissor(&scissor);
        device->DrawIndexed(6);
        device->Draw(3, 4);
        device->SetScissor(nullptr);
        image = read(color.Get());
        SAME(at(image, 1, 1), 0xFF0000FF);
        SAME(at(image, 7, 15), 0xFF0000FF);
        SAME(at(image, 8, 1), 0xFFFF0000);
        SAME(at(image, 11, 1), 0xFFFF0000);
        SAME(at(image, 12, 0), 0xFF00FF00);
        SAME(at(image, 15, 3), 0xFF000033);
        SAME(at(image, 15, 4), 0xFFFF0000);

        // A strip has the same pipeline, and lines another one
        device->ClearColor(color.Get(), blue);
        device->SetTopology(PrimitiveTopology::TriangleStrip);
        set(1, 1, 1, 1);
        device->Draw(4);
        SAME(at(read(color.Get()), 14, 14), 0xFF0000FF);
        device->ClearColor(color.Get(), blue);
        device->SetTopology(PrimitiveTopology::LineList);
        set(1, 1, 1, 1, 0, -0.5f / EDGE);
        device->Draw(2);
        image = read(color.Get());
        SAME(at(image, 8, 0), 0xFF0000FF);
        SAME(at(image, 8, 2), 0xFFFF0000);

        // Depth, then reading it while it's tested against
        auto depth = target(Format::D24S8Typeless);
        device->ClearDepth(depth.Get(), true, true, 1, 0);
        device->ClearColor(color.Get(), blue);
        state(plain.Get(), color.Get(), depth.Get());
        set(1, 1, 1, 1, 1, 0, 0.25f); // the right half
        device->DrawIndexed(6);
        set(0.4f, 1, 1, 1, 0, 0, 0.5f); // behind it
        device->DrawIndexed(6);
        image = read(color.Get());
        SAME(at(image, 12, 8), 0xFF0000FF);
        SAME(at(image, 2, 8), 0xFF000066);
        auto compared = shader(Stage::Pixel, "compared");
        state(compared.Get(), color.Get(), depth.Get(), true);
        device->SetDepthStencilState({.depth = false});
        device->SetTexture(Stage::Pixel, 2, depth.Get());
        device->SetSampler(Stage::Pixel, 14, {.filter = SamplerDesc::Filter::Point, .compare = true});
        device->DrawIndexed(6);
        image = read(color.Get());
        SAME(at(image, 12, 8), 0);
        SAME(at(image, 2, 8), 0);
        device->ClearDepth(depth.Get(), true, false, 0.75f, 0);
        device->DrawIndexed(6);
        SAME(at(read(color.Get()), 2, 8), 0xFFFFFFFF);
        device->SetTargets(color.Get(), depth.Get()); // written to as well, so it reads as zero
        device->DrawIndexed(6);
        SAME(at(read(color.Get()), 2, 8), 0);

        // Stencil: the first draw marks the right half, the second fills the rest
        device->ClearDepth(depth.Get(), true, true, 1, 7);
        device->ClearColor(color.Get(), blue);
        state(plain.Get(), color.Get(), depth.Get());
        DepthStencilState stencil{.depth = false, .stencil = true, .stencilReference = 9};
        stencil.front.pass = stencil.back.pass = StencilOp::Replace;
        device->SetDepthStencilState(stencil);
        device->SetBlendState({.writeMask = 0});
        set(1, 1, 1, 1, 1, 0);
        device->DrawIndexed(6);
        stencil.front.pass = StencilOp::Keep;
        stencil.front.compare = Compare::NotEqual;
        device->SetDepthStencilState(stencil);
        device->SetBlendState({});
        set(1, 1, 1, 1);
        device->DrawIndexed(6);
        image = read(color.Get());
        SAME(at(image, 12, 8), 0xFFFF0000);
        SAME(at(image, 2, 8), 0xFF0000FF);

        // Blending, with a factor and with only some channels
        device->ClearColor(color.Get(), blue);
        state(plain.Get(), color.Get());
        BlendState blend{.enabled = true, .source = Blend::SrcAlpha, .dest = Blend::InvSrcAlpha, .writeMask = 7};
        device->SetBlendState(blend);
        set(1, 1, 1, 0.2f);
        device->DrawIndexed(6);
        SAME(at(read(color.Get()), 5, 5), 0xFFCC0033);
        device->ClearColor(color.Get(), blue);
        blend.source = Blend::Factor;
        blend.dest = Blend::One;
        const float factors[] {0.6f, 99, 99, 99}; // DX11 clamps them too
        device->SetBlendState(blend, factors);
        device->DrawIndexed(6);
        SAME(at(read(color.Get()), 5, 5), 0xFFFF0099);
        device->SetBlendState({});

        // Textures with mip levels, missing ones, BGRA and alpha only, and parts that get replaced between two draws
        const uint32_t texels[] {0xFF0000FF, 0xFF00FF00, 0xFFFF0000, 0xFFFFFFFF}, lower[] {0xFF008000};
        TextureDesc desc{.width = 2, .height = 2, .mips = 2, .format = Format::RGBA8Unorm};
        const TextureData data[] {{texels, 8}, {lower}};
        auto texture = Ref<Texture>::Own(device->CreateTexture(desc, data));
        CHECK(texture);
        state(textured.Get(), color.Get());
        device->SetTexture(Stage::Pixel, 2, texture.Get());
        device->DrawIndexed(6);
        image = read(color.Get());
        SAME(at(image, 1, 1), texels[0]);
        SAME(at(image, 14, 1), texels[1]);
        SAME(at(image, 1, 14), texels[2]);
        SAME(at(image, 14, 14), texels[3]);
        auto both = shader(Stage::Pixel, "both");
        state(both.Get(), color.Get());
        device->DrawIndexed(6); // t5 isn't there
        SAME(at(read(color.Get()), 1, 1), 0xFF0000FF);
        device->SetTexture(Stage::Pixel, 5, texture.Get());
        device->DrawIndexed(6);
        SAME(at(read(color.Get()), 1, 1), 0xFF80FFFF);

        state(textured.Get(), color.Get());
        device->SetViewport({0, 0, EDGE / 2, EDGE, 0, 1});
        device->DrawIndexed(6);
        const uint32_t grey[] {0xFF111111, 0xFF222222, 0xFF333333, 0xFF444444};
        device->UpdateTexture(texture.Get(), 0, 0, {grey, 8});
        device->SetViewport({EDGE / 2, 0, EDGE / 2, EDGE, 0, 1});
        device->DrawIndexed(6);
        image = read(color.Get());
        SAME(at(image, 1, 1), texels[0]);
        SAME(at(image, 9, 1), grey[0]);
        SAME(at(image, 15, 15), grey[3]);
        const uint8_t alpha[] {10, 20, 30, 40};
        const TextureData alphaData{alpha};
        auto alphaOnly = Ref<Texture>::Own(device->CreateTexture({.width = 2, .height = 2, .format = Format::A8Unorm}, &alphaData));
        state(textured.Get(), color.Get());
        device->SetTexture(Stage::Pixel, 2, alphaOnly.Get());
        device->DrawIndexed(6);
        SAME(at(read(color.Get()), 1, 1), 10u << 24);

        // The colours of a 16 bit texel end up in the right channels
        const std::pair<Format, uint16_t> words[] {{Format::B5G6R5Unorm, uint16_t(31 << 11)}, {Format::B5G5R5A1Unorm, uint16_t(1 << 15 | 31 << 10)}};
        for (auto [format, word] : words) {
            const TextureData one{&word};
            auto t = Ref<Texture>::Own(device->CreateTexture({.format = format}, &one));
            CHECK(t);
            device->SetTexture(Stage::Pixel, 2, t.Get());
            device->DrawIndexed(6); // and the texture goes away before the GPU sees this
        }
        SAME(at(read(color.Get()), 1, 1), 0xFF0000FF);
        const uint8_t block[] {0x00, 0xF8, 0x00, 0xF8, 0, 0, 0, 0};
        const TextureData blocks{block};
        auto compressed = Ref<Texture>::Own(device->CreateTexture({.width = 4, .height = 4, .format = Format::BC1Unorm}, &blocks));
        device->SetTexture(Stage::Pixel, 2, compressed.Get());
        device->DrawIndexed(6);
        SAME(at(read(color.Get()), 1, 1), 0xFF0000FF);

        // A cube map's first two sides are right and left
        TextureData faces[6];
        uint32_t sides[6];
        for (uint32_t i = 0; i < 6; i++) {
            sides[i] = 0xFF000000 | (i + 1) * 0x10;
            faces[i] = {&sides[i]};
        }
        auto cube = Ref<Texture>::Own(device->CreateTexture({.layers = 6, .format = Format::RGBA8Unorm}, faces));
        auto sidesShader = shader(Stage::Pixel, "sides");
        state(sidesShader.Get(), color.Get());
        device->SetTexture(Stage::Pixel, 1, cube.Get());
        device->DrawIndexed(6);
        image = read(color.Get());
        SAME(at(image, 1, 1), 0xFF000020);
        SAME(at(image, 14, 1), 0xFF000010);

        // A buffer that changes after a draw doesn't change that draw
        state(plain.Get(), color.Get());
        set(1, 1, 1, 1);
        device->SetViewport({0, 0, EDGE / 2, EDGE, 0, 1});
        device->DrawIndexed(6);
        std::vector<Vertex> green(quad, quad + 4);
        for (auto& v : green) v.color = 0xFF00FF00;
        device->UpdateBuffer(vertices.Get(), 0, sizeof(Vertex) * 4, green.data());
        device->SetViewport({EDGE / 2, 0, EDGE / 2, EDGE, 0, 1});
        device->DrawIndexed(6);
        image = read(color.Get());
        SAME(at(image, 1, 1), 0xFF0000FF);
        SAME(at(image, 14, 14), 0xFF00FF00);

        // A compute shader that reads what was drawn, and a draw that reads its result
        auto written = target(Format::RGBA8Unorm, EDGE, true);
        auto compute = shader(Stage::Compute, "compute");
        device->ClearColor(written.Get(), black);
        device->SetTargets(nullptr, nullptr);
        device->SetShader(Stage::Compute, compute.Get());
        device->SetTexture(Stage::Compute, 2, color.Get());
        device->SetStorage(0, written.Get());
        device->Dispatch(EDGE / 8, EDGE / 8, 1);
        device->SetStorage(0, nullptr);
        auto last = target(Format::BGRA8Unorm);
        state(textured.Get(), last.Get());
        device->SetTexture(Stage::Pixel, 2, written.Get());
        device->DrawIndexed(6);
        SAME(at(read(written.Get()), 1, 1), 0xFFFF0000);
        SAME(at(read(last.Get()), 1, 1), 0xFF0000FF); // blue comes first in memory

        // Several samples for each pixel can be drawn
        auto many = Ref<Texture>::Own(device->CreateTexture({.width = EDGE, .height = EDGE, .samples = 4, .format = Format::RGBA8Unorm, .target = true}));
        CHECK(many);
        device->ClearColor(many.Get(), blue);
        state(plain.Get(), many.Get());
        device->DrawIndexed(6);

        // What can't be made says so
        std::fprintf(stderr, "Two errors are expected here:\n");
        CHECK(!device->CreateShader(Stage::Pixel, "nonsense", 8));
        CHECK(!device->CreateTexture({.width = 1, .height = 1, .format = Format(9999)}));

        // More uploads than fit into a batch, in frames that reuse the batches
        std::vector<uint32_t> big(1024 * 1024);
        for (uint32_t frame = 0; frame < 24; ++frame) {
            big[0] = 0xFF000000 | frame;
            const TextureData bigData{big.data()};
            auto t = Ref<Texture>::Own(device->CreateTexture({.width = 1024, .height = 1024, .format = Format::RGBA8Unorm}, &bigData));
            CHECK(t);
            state(textured.Get(), color.Get());
            device->SetTexture(Stage::Pixel, 2, t.Get());
            device->DrawIndexed(6);
            if (frame % 3 == 0) device->Flush();
        }

        // A window that nobody sees. Its image can be read, and is a new one after a resize.
        HWND window = CreateWindowA("STATIC", "", WS_OVERLAPPEDWINDOW, 0, 0, 200, 150, nullptr, nullptr, nullptr, nullptr);
        CHECK(window);
        auto screen = device->CreateScreen(window, EDGE, EDGE);
        CHECK(screen && screen->Image());
        for (int frame = 0; frame < 8; ++frame) {
            if (frame == 4) {
                SetWindowPos(window, nullptr, 0, 0, 320, 240, SWP_NOZORDER | SWP_NOMOVE | SWP_NOACTIVATE);
                CHECK(screen->Resize(EDGE * 2, EDGE) && screen->Image()->Desc().width == EDGE * 2);
            }
            device->ClearColor(screen->Image(), blue);
            state(plain.Get(), screen->Image());
            set(1, 1, 1, 1, 1, 0);
            device->DrawIndexed(6);
            CHECK(screen->Present(frame % 2 == 0));
            image = read(screen->Image());
            SAME(image[0], 0xFF0000FF); // BGRA
            SAME(image[screen->Image()->Desc().width - 1], 0xFF00FF00);
        }
        device->ClearState();
        screen.reset();
        DestroyWindow(window);
    }
    device->Flush();
    CHECK(device->ValidationErrors() == 0);
    owner.reset();
    std::printf("%zu-bit Vulkan drawing passed\n", sizeof(void*) * 8);
}
