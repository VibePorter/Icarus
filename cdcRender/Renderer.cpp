#include "Renderer.h"
#include "PCDX11DeviceManager.h"
#include "PCDX11RenderDevice.h"
#include "Types.h"
#include "cdcMath/Math.h"
#include "renderdevice.h"

namespace cdc {

IPCDeviceManager *CreateDeviceManager() {
	return g_CurrentRenderer == RENDERER_DX11 ? createPCDX11DeviceManager() : nullptr;
}

IPCDeviceManager *GetDeviceManager() {
	return g_CurrentRenderer == RENDERER_DX11 ? deviceManager : nullptr;
}

CommonRenderDevice *CreateRenderDevice(void *window, uint32_t width, uint32_t height) {
	return g_CurrentRenderer == RENDERER_DX11 ? createPCDX11RenderDevice(static_cast<HWND>(window), width, height, false) : nullptr;
}

}
