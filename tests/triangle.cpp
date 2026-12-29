#include <d3d11.h>
#include <d3dcompiler.h>
#include <stdio.h>
#include <string.h>

template<class T> struct Owned {
    T* p = nullptr;
    Owned() = default;
    Owned(const Owned&) = delete;
    Owned& operator=(const Owned&) = delete;
    ~Owned() { if (p) p->Release(); }
    T* operator->() const { return p; }
};
#define CHECK(call) do { HRESULT hr = (call); if (FAILED(hr)) { \
    printf("line %d HRESULT %08lx\n", __LINE__, hr); return 1; } } while (0)

int main() {
    Owned<ID3D11Device> d;
    Owned<ID3D11DeviceContext> ctx;
    CHECK(D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, 0,
        nullptr, 0, D3D11_SDK_VERSION, &d.p, nullptr, &ctx.p));
    const char source[] = R"(
        cbuffer Draw : register(b0) { uint base; };
        struct Out { float4 pos:SV_Position; float4 color:COLOR; };
        Out vertex(uint i:SV_VertexID) {
            float2 p[3]={float2(-.75,-.75),float2(.75,-.75),float2(0,.75)};
            Out o;
            o.pos = float4(p[i], base>=3 ? .75 : .25, 1);
            o.color = base>=6 ? float4(1,0,0,.5) : (base>=3 ? float4(0,1,0,1) : float4(1,0,0,1));
            return o;
        }
        float4 fragment(Out input):SV_Target { return input.color; }
    )";
    Owned<ID3DBlob> vs, ps;
    CHECK(D3DCompile(source, sizeof(source)-1, nullptr, nullptr, nullptr,
        "vertex", "vs_5_0", 0, 0, &vs.p, nullptr));
    CHECK(D3DCompile(source, sizeof(source)-1, nullptr, nullptr, nullptr,
        "fragment", "ps_5_0", 0, 0, &ps.p, nullptr));
    Owned<ID3D11VertexShader> vertex;
    Owned<ID3D11PixelShader> fragment;
    CHECK(d->CreateVertexShader(vs->GetBufferPointer(), vs->GetBufferSize(), nullptr, &vertex.p));
    CHECK(d->CreatePixelShader(ps->GetBufferPointer(), ps->GetBufferSize(), nullptr, &fragment.p));
    D3D11_TEXTURE2D_DESC desc{};
    desc.Width = desc.Height = 64;
    desc.ArraySize = desc.MipLevels = desc.SampleDesc.Count = 1;
    desc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    desc.BindFlags = D3D11_BIND_RENDER_TARGET;
    Owned<ID3D11Texture2D> target, staging;
    CHECK(d->CreateTexture2D(&desc, nullptr, &target.p));
    Owned<ID3D11RenderTargetView> view;
    CHECK(d->CreateRenderTargetView(target.p, nullptr, &view.p));
    desc.BindFlags = 0;
    desc.Usage = D3D11_USAGE_STAGING;
    desc.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
    CHECK(d->CreateTexture2D(&desc, nullptr, &staging.p));
    D3D11_RASTERIZER_DESC rs{};
    rs.FillMode = D3D11_FILL_SOLID;
    rs.CullMode = D3D11_CULL_NONE;
    rs.DepthClipEnable = TRUE;
    Owned<ID3D11RasterizerState> raster;
    CHECK(d->CreateRasterizerState(&rs, &raster.p));
    D3D11_VIEWPORT viewport{0,0,64,64,0,1};
    D3D11_TEXTURE2D_DESC depthDesc = desc;
    depthDesc.Format = DXGI_FORMAT_D32_FLOAT;
    depthDesc.Usage = D3D11_USAGE_DEFAULT;
    depthDesc.CPUAccessFlags = 0;
    depthDesc.BindFlags = D3D11_BIND_DEPTH_STENCIL;
    Owned<ID3D11Texture2D> depth;
    Owned<ID3D11DepthStencilView> dsv;
    CHECK(d->CreateTexture2D(&depthDesc, nullptr, &depth.p));
    CHECK(d->CreateDepthStencilView(depth.p, nullptr, &dsv.p));
    D3D11_BLEND_DESC blendDesc{};
    auto& rt = blendDesc.RenderTarget[0];
    rt.BlendEnable = TRUE;
    rt.SrcBlend = D3D11_BLEND_SRC_ALPHA;
    rt.DestBlend = D3D11_BLEND_INV_SRC_ALPHA;
    rt.SrcBlendAlpha = D3D11_BLEND_ONE;
    rt.DestBlendAlpha = D3D11_BLEND_INV_SRC_ALPHA;
    rt.BlendOp = rt.BlendOpAlpha = D3D11_BLEND_OP_ADD;
    rt.RenderTargetWriteMask = D3D11_COLOR_WRITE_ENABLE_ALL;
    Owned<ID3D11BlendState> blend;
    CHECK(d->CreateBlendState(&blendDesc, &blend.p));
    ctx->RSSetState(raster.p);
    ctx->RSSetViewports(1, &viewport);

    const float blue[] = {0,0,1,1};

    ctx->VSSetShader(vertex.p, nullptr, 0);
    ctx->PSSetShader(fragment.p, nullptr, 0);
    ctx->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    D3D11_BUFFER_DESC cb{};
    cb.ByteWidth = 16;
    cb.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
    Owned<ID3D11Buffer> params;
    CHECK(d->CreateBuffer(&cb, nullptr, &params.p));
    ctx->VSSetConstantBuffers(0, 1, &params.p);
    auto draw = [&](unsigned base) {
        const unsigned values[4] = {base};
        ctx->UpdateSubresource(params.p, 0, nullptr, values, 0, 0);
        ctx->Draw(3, 0);
    };
    // Logical base 0 selects near red, 3 far green and 6 half-alpha red.
    auto check = [&](unsigned first, unsigned second, bool alpha) -> int {
        ctx->OMSetRenderTargets(1, &view.p, dsv.p);
        ctx->OMSetBlendState(alpha ? blend.p : nullptr, nullptr, ~0u);
        ctx->ClearRenderTargetView(view.p, blue);
        ctx->ClearDepthStencilView(dsv.p, D3D11_CLEAR_DEPTH, 1.f, 0);
        draw(first);
        if (second != first) draw(second);
        ctx->OMSetRenderTargets(0, nullptr, nullptr);
        ctx->CopyResource(staging.p, target.p);
        D3D11_MAPPED_SUBRESOURCE map{};
        CHECK(ctx->Map(staging.p, 0, D3D11_MAP_READ, 0, &map));
        auto pixel = [&](unsigned x, unsigned y) {
            unsigned rgba;
            memcpy(&rgba, static_cast<char*>(map.pData) + y*map.RowPitch + x*4, 4);
            return rgba;
        };
        auto inside = [&](unsigned v) {
            if (!alpha) return v == (first == 3 && second == 3 ? 0xff00ff00u : 0xff0000ffu);
            const unsigned r = v & 255, b = (v >> 16) & 255;
            return (v & 0xff00ff00u) == 0xff000000u &&
                   r >= 127 && r <= 128 && b >= 127 && b <= 128;
        };
        printf("DX11 %u/%u center %08x (ABGR)\n", first, second, pixel(32,32));
        const bool ok = pixel(0,0)==0xffff0000u && inside(pixel(32,32)) &&
                        inside(pixel(16,48)) && pixel(16,16)==0xffff0000u;
        ctx->Unmap(staging.p, 0);
        return ok ? 0 : 2;
    };
    int result = check(0,0,false) || check(3,3,false) || check(0,3,false) ||
                 check(3,0,false) || check(6,6,true);
    ctx->ClearState();
    return result;
}
