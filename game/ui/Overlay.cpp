#include "Overlay.h"
#include "Dx11Overlay.h"
#include "cdcMath/Math.h"
#include "cdcRender/PCDX11RenderDevice.h"
#include "cdcRender/renderdevice.h"

std::unique_ptr<Overlay> CreateOverlay(cdc::CommonRenderDevice *renderDevice) {
	return cdc::g_CurrentRenderer == cdc::RENDERER_DX11 ?
		CreateDx11Overlay(static_cast<cdc::PCDX11RenderDevice*>(renderDevice)) : nullptr;
}
