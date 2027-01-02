#include "PPBuiltins.h"
#include "cdcRender/CommonRenderDevice.h"

using namespace cdc;

void PPFastBlur(TextureMap *src, CommonRenderTarget *dst, uint32_t passMask, bool isHorizonalPass, bool weighted) {
	g_renderDevice->recordBlur(src, dst, passMask, isHorizonalPass, weighted);
}

void PPAntiAlias(TextureMap *src, CommonRenderTarget *dst, uint32_t passMask) {
	g_renderDevice->recordAntiAlias(src, dst, passMask);
}
