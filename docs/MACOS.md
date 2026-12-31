# macOS without Wine

A 64-bit arm64 build. SDL3 provides window and input, [DXMT](https://github.com/3Shain/dxmt) provides Direct3D 11 on top of Metal as a native library.

**Status:** all sources compile and link for arm64 macOS with a cross-compiler and stub libraries. It has not been run yet, and Core Audio output of miniaudio was not compiled.

## Build

Needs macOS 14, Xcode 16 with the Metal toolchain, CMake, Ninja, Meson and SDL3. Build LLVM 15 and DXMT natively as described in DXMT's docs/DEVELOPMENT.md, then

    cmake -S . -B build-mac -G Ninja -DNATIVE_BUILD=ON -DCMAKE_BUILD_TYPE=RelWithDebInfo -DDXMT_SOURCE_DIR=/path/to/dxmt
    cmake --build build-mac
    cd build-mac && BIGFILE=/path/to/BIGFILE.000 ./dxhr --scene det_sarifhq_rail_tutorial

Run it from the build directory, which holds the shader and ID files.

## How the window gets to DXMT

DXMT expects the macOS driver of Wine and finds it with `dlsym(RTLD_DEFAULT, "macdrv_functions")`. `cdcGameShell/apple/DxmtWindow.cpp` exports that table and creates the Metal layer with SDL. HWND is the `SDL_Window*`. The table is private to DXMT, so check its layout when updating DXMT. Checked with revision f9bff57.

## Differences from Windows

* No D3DCompile. The menu uses the software renderer of the movie player instead of the GPU one.
* No videos: the decoder uses Media Foundation.
* No mouse buttons in the game, as in the Linux build.
