#pragma once
#include "render.h"
#include "cdcRender/BuiltinResources.h"
#include "cdcRender/PCDX11DeviceManager.h"
#include "cdcRender/PCDX11RenderDevice.h"
#include <d3d11.h>
#undef FindResource

uint32_t coronasPass = 0; // normally defined by the game
static PCDX11RenderDevice* device;

// Creates the engine's render device on the WARP software device.
static void createDevice() {
    loadBuiltinResources(); // reads DXHRDC.shad from the working directory, which CTest sets to res
    ID3D11Device* d3d = nullptr;
    ID3D11DeviceContext* context = nullptr;
    const D3D_FEATURE_LEVEL level = D3D_FEATURE_LEVEL_11_0;
    CHECK(SUCCEEDED(D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_WARP, nullptr, 0, &level, 1,
        D3D11_SDK_VERSION, &d3d, nullptr, &context)));
    // The engine also passes the DXGI module first.
    deviceManager = new PCDX11DeviceManager(LoadLibraryA("dxgi.dll"), LoadLibraryA("d3d11.dll"), d3d, context);
    DisplayConfig config{}; // the manager leaves it uninitialized
    config.sampleCount = 1;
    *deviceManager->getDisplayConfig() = config;
    HWND window = CreateWindowA("STATIC", "", WS_OVERLAPPED, 0, 0, 64, 64, nullptr, nullptr, nullptr, nullptr);
    CHECK(window);
    device = static_cast<PCDX11RenderDevice*>(createPCDX11RenderDevice(window, 64, 64, false));
    CHECK(device);
    g_renderDevice = device;
}
