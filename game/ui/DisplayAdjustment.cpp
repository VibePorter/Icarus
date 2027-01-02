#include "DisplayAdjustment.h"
#include <cmath>

#if defined(__APPLE__) || (defined(_WIN32) && defined(_MSC_VER) && defined(ICARUS_DISPLAY_ADJUST_DX11))
#define NOMINMAX
#include <d3d11.h>
#include "game/video/ComPtr.h"
#ifdef _WIN32
#include <d3dcompiler.h>
#else
#include "DisplayAdjustmentShaders.h"
#endif
#include <cstdio>

using icarus::video::ComPtr;
namespace icarus::ui {
namespace {
#ifdef _WIN32 // elsewhere this text is already compiled in DisplayAdjustmentShaders.h
const char shader[] = R"HLSL(
Texture2D picture : register(t0);
SamplerState pixels : register(s0);
cbuffer Adjustment : register(b0) { float gain; float offset; float2 unused; };
struct Vertex { float4 position : SV_POSITION; float2 uv : TEXCOORD0; };
Vertex vertexMain(uint id : SV_VertexID) {
    Vertex output;
    output.uv = float2((id << 1) & 2, id & 2);
    output.position = float4(output.uv.x * 2 - 1, 1 - output.uv.y * 2, 0, 1);
    return output;
}
float4 pixelMain(Vertex input) : SV_TARGET {
    float4 color = picture.SampleLevel(pixels, input.uv, 0);
    color.rgb = saturate((color.rgb - 0.5) * gain + 0.5 + offset);
    return color;
}
)HLSL";
#endif

bool failed(std::string& error, const char* step, HRESULT hr) {
    char message[100];
    std::snprintf(message, sizeof message, "%s failed (0x%08lx)", step, static_cast<unsigned long>(hr));
    error = message;
    return false;
}

// Only the state changed by the pass is saved. The engine's state cache can
// continue rendering on the next frame after the exact DX11 bindings return.
struct State {
    ID3D11DeviceContext* context;
    ComPtr<ID3D11RenderTargetView> target[8];
    ComPtr<ID3D11DepthStencilView> depth;
    ComPtr<ID3D11BlendState> blend;
    ComPtr<ID3D11DepthStencilState> stencil;
    ComPtr<ID3D11RasterizerState> raster;
    ComPtr<ID3D11VertexShader> vertex;
    ComPtr<ID3D11PixelShader> pixel;
    ComPtr<ID3D11GeometryShader> geometry;
    ComPtr<ID3D11HullShader> hull;
    ComPtr<ID3D11DomainShader> domain;
    ComPtr<ID3D11InputLayout> layout;
    ComPtr<ID3D11Buffer> vertices, constants;
    ComPtr<ID3D11ShaderResourceView> resource;
    ComPtr<ID3D11SamplerState> sampler;
    D3D11_PRIMITIVE_TOPOLOGY topology{};
    UINT stride = 0, vertexOffset = 0, mask = 0, reference = 0, viewportCount = 16;
    FLOAT factor[4]{};
    D3D11_VIEWPORT viewports[16]{};
    explicit State(ID3D11DeviceContext* c) : context(c) {
        ID3D11RenderTargetView* views[8]{};
        c->OMGetRenderTargets(8, views, depth.GetAddressOf());
        for (unsigned i = 0; i < 8; ++i) target[i].Attach(views[i]);
        c->OMGetBlendState(blend.GetAddressOf(), factor, &mask);
        c->OMGetDepthStencilState(stencil.GetAddressOf(), &reference);
        c->RSGetState(raster.GetAddressOf());
        c->RSGetViewports(&viewportCount, viewports);
        c->VSGetShader(vertex.GetAddressOf(), nullptr, nullptr);
        c->PSGetShader(pixel.GetAddressOf(), nullptr, nullptr);
        c->GSGetShader(geometry.GetAddressOf(), nullptr, nullptr);
        c->HSGetShader(hull.GetAddressOf(), nullptr, nullptr);
        c->DSGetShader(domain.GetAddressOf(), nullptr, nullptr);
        c->IAGetInputLayout(layout.GetAddressOf());
        c->IAGetVertexBuffers(0, 1, vertices.GetAddressOf(), &stride, &vertexOffset);
        c->IAGetPrimitiveTopology(&topology);
        c->PSGetConstantBuffers(0, 1, constants.GetAddressOf());
        c->PSGetShaderResources(0, 1, resource.GetAddressOf());
        c->PSGetSamplers(0, 1, sampler.GetAddressOf());
    }
    ~State() {
        auto* c = context;
        ID3D11ShaderResourceView* empty = nullptr;
        c->PSSetShaderResources(0, 1, &empty);
        ID3D11RenderTargetView* views[8]{};
        for (unsigned i = 0; i < 8; ++i) views[i] = target[i].Get();
        c->OMSetRenderTargets(8, views, depth.Get());
        c->OMSetBlendState(blend.Get(), factor, mask);
        c->OMSetDepthStencilState(stencil.Get(), reference);
        c->RSSetState(raster.Get());
        c->RSSetViewports(viewportCount, viewports);
        c->VSSetShader(vertex.Get(), nullptr, 0);
        c->PSSetShader(pixel.Get(), nullptr, 0);
        c->GSSetShader(geometry.Get(), nullptr, 0);
        c->HSSetShader(hull.Get(), nullptr, 0);
        c->DSSetShader(domain.Get(), nullptr, 0);
        c->IASetInputLayout(layout.Get());
        auto* buffer = vertices.Get();
        c->IASetVertexBuffers(0, 1, &buffer, &stride, &vertexOffset);
        c->IASetPrimitiveTopology(topology);
        buffer = constants.Get();
        c->PSSetConstantBuffers(0, 1, &buffer);
        auto* view = resource.Get();
        c->PSSetShaderResources(0, 1, &view);
        auto* filter = sampler.Get();
        c->PSSetSamplers(0, 1, &filter);
    }
};
}

struct DisplayAdjustment::Impl {
    ComPtr<ID3D11VertexShader> vertex;
    ComPtr<ID3D11PixelShader> pixel;
    ComPtr<ID3D11SamplerState> sampler;
    ComPtr<ID3D11RasterizerState> raster;
    ComPtr<ID3D11DepthStencilState> depth;
    ComPtr<ID3D11Buffer> constants;
    ComPtr<ID3D11Texture2D> copy;
    ComPtr<ID3D11ShaderResourceView> image;
    UINT width = 0, height = 0;
    DXGI_FORMAT format = DXGI_FORMAT_UNKNOWN;
};

DisplayAdjustment::DisplayAdjustment() = default;
DisplayAdjustment::~DisplayAdjustment() = default;

bool DisplayAdjustment::apply(ID3D11Device* device, ID3D11DeviceContext* context,
                              ID3D11Texture2D* backbuffer, double brightness,
                              double contrast, std::string& error) {
    error.clear();
    if (!std::isfinite(brightness) || brightness < 0.01 || brightness > 0.1 ||
        !std::isfinite(contrast) || contrast < 0.2 || contrast > 0.8) {
        error = "display adjustment is outside the Options range"; return false;
    }
    if (brightness == 0.05 && contrast == 0.5) return true;
    if (!device || !context || !backbuffer) { error = "DX11 display target is missing"; return false; }
    if (!impl) impl = std::make_unique<Impl>();
    auto& pass = *impl;
    HRESULT hr;
    if (!pass.vertex || !pass.pixel || !pass.sampler || !pass.raster ||
        !pass.depth || !pass.constants) {
        pass.vertex.Reset(); pass.pixel.Reset(); pass.sampler.Reset();
        pass.raster.Reset(); pass.depth.Reset(); pass.constants.Reset();
#ifdef _WIN32
        ComPtr<ID3DBlob> vs, ps, messages;
        hr = D3DCompile(shader, sizeof shader, "display adjustment", nullptr, nullptr,
                       "vertexMain", "vs_4_0", D3DCOMPILE_OPTIMIZATION_LEVEL3, 0, &vs, &messages);
        if (FAILED(hr)) { error = messages ? std::string(static_cast<const char*>(messages->GetBufferPointer()), messages->GetBufferSize()) : "display vertex shader compilation failed"; return false; }
        messages.Reset();
        hr = D3DCompile(shader, sizeof shader, "display adjustment", nullptr, nullptr,
                       "pixelMain", "ps_4_0", D3DCOMPILE_OPTIMIZATION_LEVEL3, 0, &ps, &messages);
        if (FAILED(hr)) { error = messages ? std::string(static_cast<const char*>(messages->GetBufferPointer()), messages->GetBufferSize()) : "display pixel shader compilation failed"; return false; }
        const void* vsCode = vs->GetBufferPointer(); const void* psCode = ps->GetBufferPointer();
        const size_t vsSize = vs->GetBufferSize(), psSize = ps->GetBufferSize();
#else
        const void* vsCode = displayVertexShader; const void* psCode = displayPixelShader;
        const size_t vsSize = sizeof displayVertexShader, psSize = sizeof displayPixelShader;
#endif
        if (FAILED(hr = device->CreateVertexShader(vsCode, vsSize, nullptr, &pass.vertex))) return failed(error, "display vertex shader", hr);
        if (FAILED(hr = device->CreatePixelShader(psCode, psSize, nullptr, &pass.pixel))) return failed(error, "display pixel shader", hr);
        D3D11_SAMPLER_DESC filter{};
        filter.Filter = D3D11_FILTER_MIN_MAG_MIP_POINT;
        filter.AddressU = filter.AddressV = filter.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP;
        filter.MaxLOD = D3D11_FLOAT32_MAX;
        if (FAILED(hr = device->CreateSamplerState(&filter, &pass.sampler))) return failed(error, "display sampler", hr);
        D3D11_RASTERIZER_DESC raster{};
        raster.FillMode = D3D11_FILL_SOLID; raster.CullMode = D3D11_CULL_NONE; raster.DepthClipEnable = TRUE;
        if (FAILED(hr = device->CreateRasterizerState(&raster, &pass.raster))) return failed(error, "display rasterizer", hr);
        D3D11_DEPTH_STENCIL_DESC depth{}; depth.DepthEnable = FALSE; depth.StencilEnable = FALSE;
        if (FAILED(hr = device->CreateDepthStencilState(&depth, &pass.depth))) return failed(error, "display depth state", hr);
        D3D11_BUFFER_DESC cb{};
        cb.ByteWidth = 16; cb.Usage = D3D11_USAGE_DEFAULT; cb.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
        if (FAILED(hr = device->CreateBuffer(&cb, nullptr, &pass.constants))) return failed(error, "display constants", hr);
    }
    D3D11_TEXTURE2D_DESC desc{};
    backbuffer->GetDesc(&desc);
    if (desc.SampleDesc.Count != 1 || desc.ArraySize != 1 || desc.MipLevels != 1 ||
        (desc.Format != DXGI_FORMAT_B8G8R8A8_UNORM && desc.Format != DXGI_FORMAT_R8G8B8A8_UNORM)) {
        error = "DX11 display target format is unsupported"; return false;
    }
    if (!pass.copy || pass.width != desc.Width || pass.height != desc.Height || pass.format != desc.Format) {
        pass.image.Reset(); pass.copy.Reset();
        desc.BindFlags = D3D11_BIND_SHADER_RESOURCE;
        desc.Usage = D3D11_USAGE_DEFAULT;
        desc.CPUAccessFlags = 0; desc.MiscFlags = 0;
        if (FAILED(hr = device->CreateTexture2D(&desc, nullptr, &pass.copy))) return failed(error, "display copy", hr);
        if (FAILED(hr = device->CreateShaderResourceView(pass.copy.Get(), nullptr, &pass.image))) return failed(error, "display copy view", hr);
        pass.width = desc.Width; pass.height = desc.Height; pass.format = desc.Format;
    }
    ComPtr<ID3D11RenderTargetView> target;
    if (FAILED(hr = device->CreateRenderTargetView(backbuffer, nullptr, &target))) return failed(error, "display target view", hr);
    State restore(context);
    ID3D11ShaderResourceView* empty = nullptr;
    context->PSSetShaderResources(0, 1, &empty);
    context->OMSetRenderTargets(0, nullptr, nullptr);
    context->CopyResource(pass.copy.Get(), backbuffer);
    const float constants[4] = {float(contrast / 0.5), float(brightness - 0.05), 0, 0};
    context->UpdateSubresource(pass.constants.Get(), 0, nullptr, constants, 0, 0);
    auto* out = target.Get();
    context->OMSetRenderTargets(1, &out, nullptr);
    context->OMSetBlendState(nullptr, nullptr, 0xffffffffu);
    context->OMSetDepthStencilState(pass.depth.Get(), 0);
    context->RSSetState(pass.raster.Get());
    const D3D11_VIEWPORT viewport{0, 0, float(desc.Width), float(desc.Height), 0, 1};
    context->RSSetViewports(1, &viewport);
    context->VSSetShader(pass.vertex.Get(), nullptr, 0);
    context->PSSetShader(pass.pixel.Get(), nullptr, 0);
    context->GSSetShader(nullptr, nullptr, 0);
    context->HSSetShader(nullptr, nullptr, 0);
    context->DSSetShader(nullptr, nullptr, 0);
    context->IASetInputLayout(nullptr);
    context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    auto* image = pass.image.Get();
    context->PSSetShaderResources(0, 1, &image);
    auto* sampler = pass.sampler.Get();
    context->PSSetSamplers(0, 1, &sampler);
    auto* cb = pass.constants.Get();
    context->PSSetConstantBuffers(0, 1, &cb);
    context->Draw(3, 0);
    return true;
}
}
#else
namespace icarus::ui {
struct DisplayAdjustment::Impl {};
DisplayAdjustment::DisplayAdjustment() = default;
DisplayAdjustment::~DisplayAdjustment() = default;
bool DisplayAdjustment::apply(ID3D11Device*, ID3D11DeviceContext*, ID3D11Texture2D*,
                              double brightness, double contrast, std::string& error) {
    error.clear();
    if (brightness == 0.05 && contrast == 0.5) return true;
    error = "display adjustment requires macOS, or Windows with DX11 and d3dcompiler";
    return false;
}
}
#endif
