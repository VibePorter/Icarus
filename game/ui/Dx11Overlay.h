#pragma once
#include "Overlay.h"

namespace cdc { class PCDX11RenderDevice; }

std::unique_ptr<Overlay> CreateDx11Overlay(cdc::PCDX11RenderDevice *renderDevice);
