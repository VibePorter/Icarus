#define NOMINMAX
#include "game/ui/DisplayAdjustment.h"
#include <d3d11.h>
#include <wrl/client.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <limits>
#include <stdexcept>
#include <string>
#include <vector>

using Microsoft::WRL::ComPtr;
#define CHECK(condition) do { if (!(condition)) throw std::runtime_error(#condition); } while (false)

static uint8_t expected(uint8_t source, double brightness, double contrast) {
    const double color = std::clamp((source / 255.0 - 0.5) * (contrast / 0.5) + 0.5 + brightness - 0.05, 0.0, 1.0);
    return uint8_t(std::lround(color * 255));
}

int main() {
    ComPtr<ID3D11Device> device;
    ComPtr<ID3D11DeviceContext> context;
    D3D_FEATURE_LEVEL level{};
    CHECK(SUCCEEDED(D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_WARP, nullptr, 0,
                                      nullptr, 0, D3D11_SDK_VERSION, &device, &level, &context)));
    const std::array<uint8_t, 16> original = {
        0, 64, 128, 255, 128, 128, 128, 128,
        255, 192, 32, 255, 17, 80, 240, 64
    }; // BGRA, four synthetic pixels
    D3D11_TEXTURE2D_DESC desc{};
    desc.Width = desc.Height = 2;
    desc.MipLevels = desc.ArraySize = 1;
    desc.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
    desc.SampleDesc.Count = 1;
    desc.Usage = D3D11_USAGE_DEFAULT;
    desc.BindFlags = D3D11_BIND_RENDER_TARGET;
    D3D11_SUBRESOURCE_DATA data{original.data(), 8, 0};
    ComPtr<ID3D11Texture2D> target;
    CHECK(SUCCEEDED(device->CreateTexture2D(&desc, &data, &target)));
    ComPtr<ID3D11RenderTargetView> view;
    CHECK(SUCCEEDED(device->CreateRenderTargetView(target.Get(), nullptr, &view)));
    auto* bound = view.Get();
    context->OMSetRenderTargets(1, &bound, nullptr);
    const D3D11_VIEWPORT viewport{0, 0, 2, 2, 0, 1};
    context->RSSetViewports(1, &viewport);
    desc.Usage = D3D11_USAGE_STAGING;
    desc.BindFlags = 0;
    desc.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
    ComPtr<ID3D11Texture2D> staging;
    CHECK(SUCCEEDED(device->CreateTexture2D(&desc, nullptr, &staging)));

    icarus::ui::DisplayAdjustment adjust;
    std::string error;
    auto read = [&] {
        context->CopyResource(staging.Get(), target.Get());
        D3D11_MAPPED_SUBRESOURCE mapped{};
        CHECK(SUCCEEDED(context->Map(staging.Get(), 0, D3D11_MAP_READ, 0, &mapped)));
        std::array<uint8_t, 16> result{};
        for (unsigned y = 0; y < 2; ++y)
            std::copy_n(static_cast<const uint8_t*>(mapped.pData) + y * mapped.RowPitch, 8, result.data() + y * 8);
        context->Unmap(staging.Get(), 0);
        return result;
    };
    CHECK(adjust.apply(device.Get(), context.Get(), target.Get(), 0.05, 0.5, error));
    CHECK(read() == original); // default profile leaves the backbuffer byte for byte
    CHECK(!adjust.apply(device.Get(), context.Get(), target.Get(),
                        std::numeric_limits<double>::quiet_NaN(), 0.5, error));
    CHECK(read() == original);

    for (const auto [brightness, contrast] : {std::pair{0.1, 0.8}, std::pair{0.01, 0.2}}) {
        context->UpdateSubresource(target.Get(), 0, nullptr, original.data(), 8, 0);
        CHECK(adjust.apply(device.Get(), context.Get(), target.Get(), brightness, contrast, error));
        const auto result = read();
        for (size_t pixel = 0; pixel < 4; ++pixel) {
            for (size_t channel = 0; channel < 3; ++channel)
                CHECK(std::abs(int(result[pixel * 4 + channel]) - int(expected(original[pixel * 4 + channel], brightness, contrast))) <= 1);
            CHECK(result[pixel * 4 + 3] == original[pixel * 4 + 3]);
        }
        ComPtr<ID3D11RenderTargetView> restored;
        context->OMGetRenderTargets(1, &restored, nullptr);
        CHECK(restored.Get() == view.Get());
        UINT count = 1; D3D11_VIEWPORT after{};
        context->RSGetViewports(&count, &after);
        CHECK(count == 1 && after.Width == 2 && after.Height == 2);
    }

    // A replacement backbuffer is accepted without retaining the old target.
    context->OMSetRenderTargets(0, nullptr, nullptr);
    view.Reset(); target.Reset(); staging.Reset();
    const std::array<uint8_t, 12> resized = {12, 48, 96, 255, 120, 140, 160, 128, 240, 200, 80, 64};
    desc.Width = 3; desc.Height = 1;
    desc.Usage = D3D11_USAGE_DEFAULT; desc.BindFlags = D3D11_BIND_RENDER_TARGET; desc.CPUAccessFlags = 0;
    D3D11_SUBRESOURCE_DATA resizedData{resized.data(), 12, 0};
    CHECK(SUCCEEDED(device->CreateTexture2D(&desc, &resizedData, &target)));
    CHECK(adjust.apply(device.Get(), context.Get(), target.Get(), 0.1, 0.8, error));
    desc.Usage = D3D11_USAGE_STAGING; desc.BindFlags = 0; desc.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
    CHECK(SUCCEEDED(device->CreateTexture2D(&desc, nullptr, &staging)));
    context->CopyResource(staging.Get(), target.Get());
    D3D11_MAPPED_SUBRESOURCE mapped{};
    CHECK(SUCCEEDED(context->Map(staging.Get(), 0, D3D11_MAP_READ, 0, &mapped)));
    const auto* pixels = static_cast<const uint8_t*>(mapped.pData);
    for (size_t pixel = 0; pixel < 3; ++pixel)
        for (size_t channel = 0; channel < 3; ++channel)
            CHECK(std::abs(int(pixels[pixel * 4 + channel]) - int(expected(resized[pixel * 4 + channel], 0.1, 0.8))) <= 1);
    context->Unmap(staging.Get(), 0);
}
