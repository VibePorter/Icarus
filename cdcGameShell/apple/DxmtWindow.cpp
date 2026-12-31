// Lets a native (non-Wine) build of DXMT present into an SDL window.
//
// To create a swap chain, DXMT turns a HWND into a CAMetalLayer. It asks the macOS driver of
// Wine for that, through a table it finds with dlsym(RTLD_DEFAULT, "macdrv_functions").
// This file provides that table from the executable. HWND is the SDL_Window* itself.
// The layout must match struct macdrv_functions_t in DXMT, src/winemetal/unix/winemetal_unix.c
// (checked with revision f9bff57).
#include <cstdio>
#include <new>
#include <objc/message.h>
#include <objc/runtime.h>
#include <SDL3/SDL.h>
#include <SDL3/SDL_metal.h>

namespace {

struct WinData {
	void *hwnd;
	void *cocoaWindow;
	void *cocoaView;
	void *clientCocoaView; // passed to createMetalView, here the SDL_Window*
};

WinData *getWinData(void *hwnd) {
	return new WinData {hwnd, nullptr, nullptr, hwnd};
}

void releaseWinData(WinData *data) {
	delete data;
}

void *createMetalView(void *window, void *mtlDevice) {
	// Touches AppKit, so the swap chain must be created on the main thread.
	SDL_MetalView view = SDL_Metal_CreateView(static_cast<SDL_Window*>(window));
	if (!view) {
		std::fprintf(stderr, "SDL_Metal_CreateView: %s\n", SDL_GetError());
		return nullptr;
	}
	void *layer = SDL_Metal_GetLayer(view);
	// layer.device = mtlDevice
	reinterpret_cast<void (*)(void*, SEL, void*)>(objc_msgSend)(
		layer, sel_registerName("setDevice:"), mtlDevice);
	return view;
}

void *getMetalLayer(void *view) {
	return SDL_Metal_GetLayer(view);
}

void releaseMetalView(void *view) {
	SDL_Metal_DestroyView(view);
}

}

extern "C" {

struct IcarusMacdrvFunctions {
	void (*initDisplayDevices)(signed char);
	WinData *(*getWinData)(void *hwnd);
	void (*releaseWinData)(WinData *data);
	void *(*getCocoaWindow)(void *hwnd, signed char requireOnScreen);
	void *(*createMetalDevice)();
	void (*releaseMetalDevice)(void *device);
	void *(*viewCreateMetalView)(void *view, void *device);
	void *(*viewGetMetalLayer)(void *metalView);
	void (*viewReleaseMetalView)(void *metalView);
	void (*onMainThread)(void *block);
};

extern __attribute__((visibility("default"), used)) const IcarusMacdrvFunctions macdrv_functions;
const IcarusMacdrvFunctions macdrv_functions = {
	nullptr,
	getWinData,
	releaseWinData,
	nullptr,
	nullptr,
	nullptr,
	createMetalView,
	getMetalLayer,
	releaseMetalView,
	nullptr,
};

}
