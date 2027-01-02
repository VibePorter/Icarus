# RHI plan

Issue #26. An RHI, or rendering hardware interface, is the small set of graphics operations that a renderer needs from an API such as DX11 or Vulkan.

Decided on 2027-01-02: **the DX11 renderer stays as it is, and a second renderer gets built next to it on top of the RHI.** One of them is chosen when the game starts, with DX11 as the default. So there is always a reference that works, and no step can break the game halfway. The price: until one of them is dropped, whatever is added to drawing has to be added to both. The first version of this plan wanted to convert the DX11 renderer itself. It is in the git history.

The two renderers are:

* **DX11**, what there is now. It calls DX11 directly and never goes through the RHI.
* **RHI with Vulkan**, #27. Vulkan is the only backend for now. There is no DX11 or DX12 backend of the RHI.

The RHI is written in C++ like the engine. The Vulkan test program in `rust/crates/icarus-vulkan` is not part of it. It stays as an example that draws the same triangles as the DX11 probe, see [RENDERER](RENDERER.md).

## The layers

| Layer | What it is | Now |
| --- | --- | --- |
| Game and engine | Decide what is drawn, and talk to `CommonRenderDevice` and the other general classes of `cdcRender` | No longer names DX11 classes |
| Renderer | Passes, materials, lights, order of drawing | `PCDX11RenderDevice` and its classes. The second renderer will be another `CommonRenderDevice` |
| RHI | Buffers, images, shaders, states, draws | `rhi/Rhi.h`. The game doesn't use it yet |
| Backend | One API | `rhi/vulkan`, the only one planned |

`CommonRenderDevice` is not the RHI. It knows scenes, materials and lights, which no backend should have to know.

## Order

1. **The engine stops naming DX11.** Done. Outside of `cdcRender` nobody casts to `PCDX11` classes or includes their headers, except for the overlay below. `cdcRender/Renderer.cpp` is the one place that creates a renderer.
   * `CommonRenderDevice` starts, records and shows frames, and makes the targets, blur and antialiasing of `postprocessing`
   * `game/ui/Overlay.h` is what a renderer does over the scene: windows of ImGui, movies, videos, device screens, the brightness and contrast options, and reading the screen for captures. `Dx11Overlay.cpp` is the one for DX11
   * `game/ui/Picture.h` is an image that movies, videos, screens and ImGui share. Everybody who keeps one counts, and `FrameImages` keeps what ImGui draws until the frame is drawn
2. **Shaders for Vulkan.** The shaders of the game are compiled for DX11 (DXBC), and Vulkan needs SPIR-V. Settled: [dxbc-spirv](https://github.com/doitsujin/dxbc-spirv) (MIT, C++), as a library. It builds with MSVC for x64 and Win32 and translated all 18,065 different shaders of the game, in 2.7 ms on average and 7.1 ms at most. `spirv-val` found nothing wrong in every eighth of them. So a shader is translated when it is first used, and no translated shader gets stored. Its output needs Vulkan 1.3. Done: `rhi/ShaderTranslator.h`, with the library in `3rdParty/dxbc-spirv`
3. **The RHI with its Vulkan backend.** Done: `rhi/Rhi.h` and `rhi/vulkan`
   * It works like the part of DX11 that the engine uses: state is set piece by piece, then drawn with. Passes, barriers and pipelines are the backend's own business, so the second renderer can follow the first one closely
   * Commands are handed over in batches, three at most at once. What a batch uses stays alive until the GPU is done with it
   * Dynamic buffers keep their bytes, and every batch that uses one gets a copy. Filling one with what it already has costs nothing on the GPU
   * A window shows a copy of an image of its own. So that image can be read at any time, and resizing the window doesn't disturb drawing
   * It needs Vulkan 1.3 with `VK_EXT_robustness2` for empty slots, and loads the driver at run time. The game starts without Vulkan too
   * Shaders are linked by register, as in DX11: a pixel shader has to take the outputs of its vertex shader in the same registers
4. **The second renderer**, behind a start option: depth and level geometry, then materials, lights, effects, postprocessing. What it can't draw yet is missing, and does not fall back to DX11.
5. **Menus, HUD, video and the debug windows on Vulkan.** They need an `Overlay` of their own, because they can't share the device of DX11.

## Checks

* Each step: the four test suites with the DX11 probes (`dx11_triangle`, `dx11_resources`, `dx11_draw`), and both game builds.
* From step 4 on, both renderers draw the same made-up scenes offscreen and a test compares the pixels, with a small tolerance because the APIs round differently. That does not prove that a whole level looks the same.
* `vulkan_rhi` draws with each part of the RHI and reads the pixels back. If the Vulkan SDK is installed, its validation layer must not find a mistake. That was checked on one NVIDIA card (RTX 5080) under Windows, the layer only for x64.
* The Vulkan tests need a driver. Without one they say that they were skipped, and don't count as passed.
* An image stays valid until the GPU last used it. Tests cover resizing, unloading and a video that changes frames.
* CPU time for recording and GPU time get measured apart, with the same scene and settings, before anybody claims that one renderer is as fast as the other.
