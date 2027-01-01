# macOS without Wine

A 64-bit arm64 build. SDL3 provides window and input, [DXMT](https://github.com/3Shain/dxmt) provides Direct3D 11 on top of Metal as a native library.

**Status:** runs. Checked on 2026-12-31 with macOS 27.3, Xcode 27.3, SDL 3.4.22 and DXMT f9bff57 on an Apple silicon Mac, RelWithDebInfo, Rust off. See "Checks" below.

## Build

Meant for macOS 14 and later, but only macOS 27 was tried. Needs Xcode 16 with the Metal toolchain, CMake, Ninja, Meson and SDL3. Build LLVM 15 and DXMT natively as described in DXMT's docs/DEVELOPMENT.md, then

    cmake -S . -B build-mac -G Ninja -DNATIVE_BUILD=ON -DCMAKE_BUILD_TYPE=RelWithDebInfo -DDXMT_SOURCE_DIR=/path/to/dxmt
    cmake --build build-mac
    cd build-mac && BIGFILE=/path/to/BIGFILE.000 ./dxhr --scene det_sarifhq_rail_tutorial

Run it from the build directory, which holds the shader and ID files. `DXMT_LOG_LEVEL=error` hides harmless warnings of DXMT about functions it does not implement natively, one of them on every frame.

If LLVM is inside of the DXMT checkout, `native_llvm_path` has to be relative to it (`toolchains/llvm`). Meson refuses the absolute path.

## How the window gets to DXMT

DXMT expects the macOS driver of Wine and finds it with `dlsym(RTLD_DEFAULT, "macdrv_functions")`. `cdcGameShell/apple/DxmtWindow.cpp` exports that table and creates the Metal layer with SDL. HWND is the `SDL_Window*`. The table is private to DXMT, so check its layout when updating DXMT. Checked with revision f9bff57.

## Differences from Windows

* No D3DCompile. The shaders of the GPU menu renderer and of brightness and contrast come compiled, in `game/ui/Movie/Dx11MovieShaders.h` and `game/ui/DisplayAdjustmentShaders.h`. They were made with vkd3d 2.2 from the HLSL in `Dx11MovieRenderer.cpp` and `DisplayAdjustment.cpp` and have to be made again when that changes. vkd3d is not needed to build.
* Videos are decoded by pl_mpeg and heard through miniaudio, instead of Media Foundation and XAudio2. See [VIDEO](VIDEO.md).
* No mouse buttons in the game, as in the Linux build.
* Keypads and electronic newspapers close at once. `spinnycube.cpp` opens their movies only on Windows.
* A file that is missing stops the game, Windows only prints a message. Units list objects such as `base_computer` that have no file, so these are skipped before loading.

## Checks

After the merge with `native-resources` da857a9: the first level and `det_city_sarif` load, draw and unload, and the six menu modes pass. 42 of 44 tests pass in a copy without the stop for other systems and with stand-ins for functions of Windows, the other two were not built. The 9 tests of `tools` pass. The rest was checked before:

* `det_sarifhq_rail_tutorial` loads, draws with its scenery from the spawn point and unloads, exit code 0 (`ICARUS_SCENE_SMOKE`, `ICARUS_SCENE_CYCLES=1`, `ICARUS_SCENE_SCENERY=1`, `ICARUS_SCENE_VIEW=spawn`). The Metal validation layer (`MTL_DEBUG_LAYER=1`) reports nothing.
* `ICARUS_MENU_SMOKE` with `newgame`, `back`, `exit`, `pause`, `pause-mouse` and `objectives` exits with 0.
* The main menu runs at 120 fps on a 120 Hz display, 10 with the software renderer. On 12 of its screens at most 0.01% of the pixels differ from the software renderer by more than 4 of 255. The original fixtures of `tools/movie_menu_dx11.cpp` pass.
* Brightness and contrast: `tests/display_adjust.cpp` passes on Metal, built by hand with AddressSanitizer. In the main menu every pixel is within rounding of the formula at 0.1/0.8 and 0.01/0.2, and the default values change nothing (`ICARUS_DISPLAY_SMOKE`).
* A normal run took Cocoa key and mouse events: walking, turning, the pause menu, moving through the main menu with the arrows, and a click on New Game, which opened the choice of difficulty. The options screen was not checked. About 120 frames per second in the level in a 1280x720 window.
* Core Audio gets sound from miniaudio, 48 kHz stereo. Only the samples were measured. The main menu was silent until something in it was selected.
* The AMD logo and the opening video play, with sound, and Escape skips. The numbers are in [VIDEO](VIDEO.md).
* movie_startup, movie_script, movie_runtime, movie_parser and movie_render pass, compiled by hand, because tests/CMakeLists.txt stops outside of Windows.

On Windows, merged with `native-resources` 7f8ff6b: all tests pass on x64 (50) and x86 (52), also with AddressSanitizer (46 and 48), the game and `tools` build, and the accelerated opening video of [VIDEO](VIDEO.md) reaches its end at 210.250 seconds on both. MSVC needs C11 for libdeflate, which then does without atomics. Nobody looked at the picture there.

Not run on macOS: `archive` and `archive_loader`, other levels, macOS before 27, and a comparison with pictures from Windows. Cube maps are now created with six faces on every platform, so pictures with reflections are expected to differ from older ones on Windows too.
