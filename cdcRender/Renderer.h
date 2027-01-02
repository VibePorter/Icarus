#pragma once
#include <cstdint>

namespace cdc {

class CommonRenderDevice;
class IPCDeviceManager;

// Which renderer runs is decided here, by g_CurrentRenderer. The rest of the engine only knows the general classes.

// Before there is a window. Null if the system can't do it.
IPCDeviceManager *CreateDeviceManager();
IPCDeviceManager *GetDeviceManager(); // null before that
// Also sets g_renderDevice. The window is a HWND.
CommonRenderDevice *CreateRenderDevice(void *window, uint32_t width, uint32_t height);

}
